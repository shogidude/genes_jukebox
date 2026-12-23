// SPDX-License-Identifier: Apache-2.0
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "audio.h"
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <miniaudio.h>
#include <mutex>
#include <thread>
namespace gene {
struct AudioEngine::Impl {
  struct Sample {
    float l = 0, r = 0;
    double position = 0;
    int item = -1;
    quint64 generation = 0;
    bool end = false;
    bool terminal = false;
  };
  static constexpr size_t capacity = 32768, eventCapacity = 4096;
  std::array<Sample, capacity> ring;
  std::array<AudioEvent, eventCapacity> eventRing;
  std::atomic<size_t> read{0}, write{0}, er{0}, ew{0};
  std::atomic_bool active{false}, quit{false}, lost{false}, done{true},
      priming{true};
  std::atomic<quint64> epoch{1}, underflows{0};
  std::atomic<double> pos{0}, abA{-1}, abB{-1};
  std::atomic<int> item{-1}, stopIndex{-1};
  std::atomic<float> level{0}, bass{0}, treble{0}, transient{0};
  std::atomic<unsigned> callbackDepth{0};
  std::array<float, 4096> visualSamples{};
  std::atomic<size_t> visualRead{0}, visualWrite{0};
  std::thread visualWorker;
  int rate;
  bool test;
  ma_context context{};
  ma_device device{};
  bool contextReady = false, deviceReady = false;
  std::vector<ma_device_id> deviceIds;
  QStringList names;
  ma_device_id pinnedDevice{};
  bool selectedDefault = true;
  std::chrono::steady_clock::time_point lastDeviceCheck{};
  void enumerate() {
    names.clear();
    deviceIds.clear();
    if (!contextReady || context.backend == ma_backend_null)
      return;
    ma_device_info *infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, &infos, &count, nullptr, nullptr) ==
        MA_SUCCESS)
      for (ma_uint32 i = 0; i < count; ++i) {
        deviceIds.push_back(infos[i].id);
        names << QString::fromUtf8(infos[i].name);
      }
  }
  std::mutex mutex;
  std::condition_variable wake;
  QVector<QueueEntry> plan;
  double start = 0;
  int startItem = 0;
  QString error;
  DspSettings dsp;
  int norm = 1;
  double fade = 0;
  bool albumGapless = true;
  QHash<QString, double> albumLevels;
  QHash<QString, Track> measurements;
  QHash<QString, double> visitGains;
  double gainFor(const QueueEntry &entry, int mode,
                 const QHash<QString, double> &levels) {
    std::lock_guard lock(mutex);
    if (visitGains.contains(entry.occurrence))
      return visitGains[entry.occurrence];
    auto track = entry.track;
    auto m = measurements.constFind(track.path);
    if (m != measurements.cend() && m->identity == track.identity) {
      track.loudness = m->loudness;
      track.peak = m->peak;
    }
    double gain = Dsp::normalization(
        track, mode,
        levels.value(track.releaseKey,
                     std::numeric_limits<double>::quiet_NaN()));
    visitGains[entry.occurrence] = gain;
    return gain;
  }
  std::thread worker;
  Impl(bool t, int r) : rate(r), test(t) {}
  void event(AudioEvent e) {
    auto w = ew.load(std::memory_order_relaxed),
         r = er.load(std::memory_order_acquire);
    if (w - r < eventCapacity) {
      eventRing[w % eventCapacity] = e;
      ew.store(w + 1, std::memory_order_release);
    }
  }
  void output(float *out, size_t frames) {
    callbackDepth.fetch_add(1, std::memory_order_acquire);
    struct Exit {
      std::atomic<unsigned> &depth;
      ~Exit() { depth.fetch_sub(1, std::memory_order_release); }
    } exit{callbackDepth};
    std::fill(out, out + frames * 2, 0.0f);
    if (!active.load(std::memory_order_acquire) || lost)
      return;
    auto generation = epoch.load();
    if (priming.load()) {
      auto r = read.load(std::memory_order_relaxed),
           w = write.load(std::memory_order_acquire);
      while (r < w && ring[r % capacity].generation != generation)
        ++r;
      read.store(r, std::memory_order_release);
      if (w - r < std::max<size_t>(1024, frames) && !done)
        return;
      priming = false;
    }
    double sum = 0;
    AudioEvent e;
    bool had = false;
    for (size_t i = 0; i < frames; ++i) {
      Sample s;
      bool got = false;
      while (true) {
        auto r = read.load(std::memory_order_relaxed);
        if (r == write.load(std::memory_order_acquire))
          break;
        s = ring[r % capacity];
        if (s.generation == generation && stopIndex >= 0 &&
            s.item > stopIndex) {
          active = false;
          break;
        }
        read.store(r + 1, std::memory_order_release);
        if (epoch.load(std::memory_order_acquire) != generation || !active)
          break;
        if (s.generation == generation) {
          got = true;
          break;
        }
      }
      if (!got) {
        if (epoch.load() != generation || !active)
          break;
        if (!done)
          underflows.fetch_add(1);
        else
          active = false;
        break;
      }
      out[i * 2] = s.l;
      out[i * 2 + 1] = s.r;
      sum += double(s.l) * s.l + double(s.r) * s.r;
      auto vw = visualWrite.load(std::memory_order_relaxed),
           vr = visualRead.load(std::memory_order_acquire);
      if (vw - vr < visualSamples.size()) {
        visualSamples[vw % visualSamples.size()] = (s.l + s.r) * .5f;
        visualWrite.store(vw + 1, std::memory_order_release);
      }
      if (e.item != s.item && had) {
        event(e);
        e = {};
      }
      e.item = s.item;
      e.listened += 1.0 / rate;
      e.position = s.position;
      e.ended = s.end;
      had = true;
      pos = s.position;
      item = s.item;
      if (s.end) {
        event(e);
        e = {};
        had = false;
      }
      if (s.terminal) {
        active = false;
        break;
      }
    }
    if (had)
      event(e);
    level = float(std::sqrt(sum / std::max<size_t>(1, frames * 2)));
  }
  void open(int index) {
    active = false;
    if (deviceReady) {
      ma_device_uninit(&device);
      deviceReady = false;
    }
    lost = true;
    if (test) {
      lost = false;
      return;
    }
    if (!contextReady || context.backend == ma_backend_null)
      throw Error("No native audio output is available. Choose an output "
                  "device after connecting it.");
    ma_device_info *infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, &infos, &count, nullptr, nullptr) !=
        MA_SUCCESS)
      throw Error("Cannot enumerate audio outputs.");
    selectedDefault = index < 0;
    bool found = false;
    for (ma_uint32 i = 0; i < count; ++i)
      if ((selectedDefault && infos[i].isDefault) ||
          (!selectedDefault && size_t(index) < deviceIds.size() &&
           ma_device_id_equal(&infos[i].id, &deviceIds[size_t(index)]))) {
        pinnedDevice = infos[i].id;
        found = true;
        break;
      }
    if (!found)
      throw Error("Output device is unavailable. Choose an output explicitly.");
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = rate;
    cfg.periodSizeInFrames = 512;
    cfg.pUserData = this;
    // An explicit endpoint disables default-device routing (and PulseAudio
    // stream movement), so unplugging headphones cannot silently use speakers.
    cfg.playback.pDeviceID = &pinnedDevice;
    cfg.wasapi.noAutoStreamRouting = MA_TRUE;
    cfg.dataCallback = [](ma_device *d, void *out, const void *,
                          ma_uint32 frames) {
      static_cast<Impl *>(d->pUserData)
          ->output(static_cast<float *>(out), frames);
    };
    cfg.notificationCallback = [](const ma_device_notification *n) {
      auto p = static_cast<Impl *>(n->pDevice->pUserData);
      if (n->type == ma_device_notification_type_stopped ||
          n->type == ma_device_notification_type_rerouted) {
        p->active = false;
        p->lost = true;
      }
    };
    if (ma_device_init(&context, &cfg, &device) != MA_SUCCESS)
      throw Error(
          "Cannot open audio output. Choose another device explicitly.");
    deviceReady = true;
    if (int(device.sampleRate) != rate)
      throw Error("Output cannot provide the requested processing rate.");
    if (ma_device_start(&device) != MA_SUCCESS)
      throw Error("Cannot start audio output.");
    lost = false;
  }
  void produce() {
    quint64 previous = 0;
    while (!quit) {
      quint64 generation;
      QVector<QueueEntry> tracks;
      double seekTo;
      int first;
      {
        std::unique_lock lock(mutex);
        wake.wait_for(lock, std::chrono::milliseconds(20),
                      [&] { return quit || epoch.load() != previous; });
        if (quit)
          return;
        generation = epoch.load();
        if (generation == previous)
          continue;
        previous = generation;
        tracks = plan;
        seekTo = start;
        first = startItem;
        int boundary = stopIndex.load();
        if (boundary >= 0 && boundary + 1 < tracks.size())
          tracks.resize(boundary + 1);
      }
      if (tracks.isEmpty()) {
        if (epoch == generation)
          done = true;
        continue;
      }
      done = false;
      Dsp processor(rate);
      std::unique_ptr<Decoder> decoder, next;
      std::vector<float> tail, head, block(2048);
      PeakProtector protector(rate);
      QVector<std::optional<double>> fixedGains(tracks.size());
      std::array<Sample, 13> delayed;
      size_t submitted = 0;
      auto pushOne = [&](Sample sample) {
        auto limited = protector.push(sample.l, sample.r);
        size_t slot = submitted % delayed.size();
        delayed[slot] = sample;
        ++submitted;
        if (submitted <= PeakProtector::latency)
          return true;
        Sample ready =
            delayed[(submitted - 1 - PeakProtector::latency) % delayed.size()];
        ready.l = limited[0];
        ready.r = limited[1];
        while (!quit && epoch == generation) {
          auto w = write.load(std::memory_order_relaxed),
               r = read.load(std::memory_order_acquire);
          if (w - r < capacity) {
            ring[w % capacity] = ready;
            write.store(w + 1, std::memory_order_release);
            return true;
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
      };
      auto push = [&](const float *pcm, size_t n, int idx, double begin,
                      bool last) {
        for (size_t at = 0; at < n; ++at)
          if (!pushOne({pcm[at * 2], pcm[at * 2 + 1],
                        begin + double(at + 1) / rate, idx, generation,
                        last && at + 1 == n}))
            return false;
        return epoch == generation && !quit;
      };
      for (int idx = first; idx < tracks.size() && !quit && epoch == generation;
           ++idx) {
        try {
          if (!decoder) {
            decoder = std::make_unique<Decoder>(tracks[idx].track.path,
                                                tracks[idx].track.identity,
                                                rate, &quit);
            double resume = idx == first ? seekTo : tracks[idx].resumePosition;
            if (resume > 0)
              decoder->seek(resume);
          }
          DspSettings settings;
          int mode;
          double fadeSeconds;
          bool preserve;
          QHash<QString, double> levels;
          {
            std::lock_guard lock(mutex);
            settings = dsp;
            mode = norm;
            fadeSeconds = fade;
            preserve = albumGapless;
            levels = albumLevels;
          }
          processor.settings(settings);
          if (idx == first)
            processor.reset();
          if (!fixedGains[idx])
            fixedGains[idx] = gainFor(tracks[idx], mode, levels);
          double gain = *fixedGains[idx];
          bool sameAlbum =
              idx + 1 < tracks.size() && !tracks[idx].track.album.isEmpty() &&
              tracks[idx].track.releaseKey ==
                  tracks[idx + 1].track.releaseKey &&
              ((tracks[idx].track.disc == tracks[idx + 1].track.disc &&
                tracks[idx].track.track > 0 &&
                tracks[idx + 1].track.track == tracks[idx].track.track + 1) ||
               (tracks[idx + 1].track.disc == tracks[idx].track.disc + 1 &&
                tracks[idx + 1].track.track == 1 &&
                tracks[idx].track.trackTotal > 0 &&
                tracks[idx].track.track == tracks[idx].track.trackTotal));
          size_t fadeFrames =
              idx + 1 < tracks.size() && !(preserve && sameAlbum) &&
                      tracks[idx].resumePosition == 0 &&
                      tracks[idx + 1].resumePosition == 0
                  ? size_t(std::clamp(fadeSeconds, 0.0, 12.0) * rate)
                  : 0;
          if (fadeFrames) {
            double shortest = std::min(tracks[idx].track.duration,
                                       tracks[idx + 1].track.duration);
            if (shortest > 0)
              fadeFrames = std::min(fadeFrames, size_t(shortest * rate / 2));
          }
          tail.clear();
          double outputPos = decoder->position();
          bool end = false;
          while (!quit && epoch == generation) {
            double a = abA.load(), b = abB.load();
            if (a >= 0 && b > a && decoder->position() >= b) {
              decoder->seek(a);
              outputPos = a;
              tail.clear();
              processor.reset();
            }
            size_t request = 1024;
            if (a >= 0 && b > a)
              request = std::max<size_t>(
                  1,
                  std::min<size_t>(
                      request,
                      size_t(std::max(0.0, (b - decoder->position()) * rate))));
            auto count = decoder->read(block.data(), request);
            end = count == 0;
            if (count) {
              for (size_t i = 0; i < count * 2; ++i)
                block[i] *= float(gain);
              tail.insert(tail.end(), block.begin(), block.begin() + count * 2);
            }
            size_t ready =
                tail.size() / 2 > fadeFrames ? tail.size() / 2 - fadeFrames : 0;
            if (end && idx + 1 >= tracks.size())
              ready = tail.size() / 2;
            if (ready) {
              std::lock_guard lock(mutex);
              processor.settings(dsp);
            }
            if (ready) {
              processor.process(tail.data(), ready);
              if (!push(tail.data(), ready, idx, outputPos,
                        end && fadeFrames == 0)) {
                break;
              }
              outputPos += double(ready) / rate;
              tail.erase(tail.begin(), tail.begin() + ready * 2);
            }
            if (end)
              break;
          }
          if (epoch != generation || quit)
            break;
          if (idx + 1 < tracks.size()) {
            try {
              next = std::make_unique<Decoder>(tracks[idx + 1].track.path,
                                               tracks[idx + 1].track.identity,
                                               rate, &quit);
              if (tracks[idx + 1].resumePosition > 0)
                next->seek(tracks[idx + 1].resumePosition);
            } catch (const std::exception &e) {
              std::lock_guard lock(mutex);
              error = QString::fromUtf8(e.what());
            }
          }
          if (next && !tail.empty() && fadeFrames) {
            head.resize(tail.size());
            size_t n = next->read(head.data(), head.size() / 2);
            head.resize(n * 2);
            size_t total = std::min(tail.size(), head.size()) / 2;
            if (!fixedGains[idx + 1])
              fixedGains[idx + 1] = gainFor(tracks[idx + 1], mode, levels);
            double nextGain = *fixedGains[idx + 1];
            for (auto &f : head)
              f *= float(nextGain);
            std::vector<float> mixed(total * 2);
            Dsp::crossfade(mixed.data(), tail.data(), head.data(), total, 0,
                           total);
            processor.process(mixed.data(), total);
            push(mixed.data(), total, idx, outputPos, true);
            tail.erase(tail.begin(), tail.begin() + total * 2);
            outputPos += double(total) / rate;
          }
          if (!tail.empty()) {
            processor.process(tail.data(), tail.size() / 2);
            push(tail.data(), tail.size() / 2, idx, outputPos, true);
          }
          if (submitted &&
              delayed[(submitted - 1) % delayed.size()].item == idx)
            delayed[(submitted - 1) % delayed.size()].end = true;
          decoder = std::move(next);
        } catch (const std::exception &e) {
          std::lock_guard lock(mutex);
          error = QString("%1: %2").arg(tracks[idx].track.title,
                                        QString::fromUtf8(e.what()));
          decoder.reset();
        }
      }
      if (epoch == generation && submitted) {
        delayed[(submitted - 1) % delayed.size()].terminal = true;

        // For very short inputs, supply the full delay, then emit only real
        // frames.
        for (size_t i = 0; i < PeakProtector::latency; ++i)
          if (!pushOne({}))
            break;
      }
      if (epoch == generation)
        done = true;
    }
  }
};
AudioEngine::AudioEngine(bool test, int rate)
    : p(std::make_unique<Impl>(test, rate)) {
  if (!test) {
    p->contextReady =
        ma_context_init(nullptr, 0, nullptr, &p->context) == MA_SUCCESS;
    p->enumerate();
    try {
      p->open(-1);
    } catch (const std::exception &e) {
      p->error = QString::fromUtf8(e.what());
      p->lost = true;
    }
  }
  p->worker = std::thread([this] { p->produce(); });
  p->visualWorker = std::thread([this] {
    double low = 0, slow = 0, previous = 0;
    while (!p->quit) {
      auto r = p->visualRead.load(std::memory_order_relaxed),
           w = p->visualWrite.load(std::memory_order_acquire);
      double lowSum = 0, highSum = 0, fullSum = 0;
      size_t count = 0;
      while (r < w) {
        double x = p->visualSamples[r % p->visualSamples.size()];
        ++r;
        ++count;
        low += .025 * (x - low);
        slow += .35 * (x - slow);
        lowSum += low * low;
        highSum += (x - slow) * (x - slow);
        fullSum += x * x;
      }
      p->visualRead.store(r, std::memory_order_release);
      if (count) {
        double energy = std::sqrt(fullSum / count);
        p->bass = std::sqrt(lowSum / count);
        p->treble = std::sqrt(highSum / count);
        p->transient = std::max(0.0, energy - previous);
        previous = previous * .8 + energy * .2;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
}
AudioEngine::~AudioEngine() {
  p->active = false;
  p->quit = true;
  p->wake.notify_all();
  if (p->worker.joinable())
    p->worker.join();
  if (p->visualWorker.joinable())
    p->visualWorker.join();
  if (p->deviceReady)
    ma_device_uninit(&p->device);
  if (p->contextReady)
    ma_context_uninit(&p->context);
}
QStringList AudioEngine::devices() {
  p->enumerate();
  return p->names;
}
void AudioEngine::checkDevice() {
  auto now = std::chrono::steady_clock::now();
  if (p->test || p->lost || !p->deviceReady ||
      now - p->lastDeviceCheck < std::chrono::seconds(2))
    return;
  p->lastDeviceCheck = now;
  ma_device_info *infos = nullptr;
  ma_uint32 count = 0;
  bool present = false;
  if (ma_context_get_devices(&p->context, &infos, &count, nullptr, nullptr) ==
      MA_SUCCESS)
    for (ma_uint32 i = 0; i < count; ++i)
      if (ma_device_id_equal(&infos[i].id, &p->pinnedDevice) &&
          (!p->selectedDefault || infos[i].isDefault))
        present = true;
  if (!present)
    requireDeviceSelection();
}
void AudioEngine::chooseDevice(int i) { p->open(i); }
void AudioEngine::requireDeviceSelection() {
  p->active = false;
  p->lost = true;
}
void AudioEngine::load(const QVector<QueueEntry> &plan, double position) {
  pause();
  {
    std::lock_guard lock(p->mutex);
    if (position <= 0)
      p->visitGains.clear();
    p->plan = plan;
    p->start = position;
    p->startItem = 0;
    p->done = false;
    p->priming = true;
    p->epoch++;
    p->pos = position;
    p->item = plan.isEmpty() ? -1 : 0;
    p->stopIndex = -1;
  }
  p->wake.notify_all();
}
void AudioEngine::play() {
  if (p->lost)
    throw Error("Output changed or disconnected. Choose an output device, then "
                "press Play.");
  p->active = true;
}
void AudioEngine::pause() {
  p->active = false;
  while (p->callbackDepth.load(std::memory_order_acquire))
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}
bool AudioEngine::playing() const { return p->active; }
void AudioEngine::seek(double sec) {
  bool active = p->active;
  pause();
  {
    std::lock_guard lock(p->mutex);
    p->start = std::max(0.0, sec);
    p->startItem = std::max(0, p->item.load());
    p->pos = p->start;
    p->done = false;
    p->priming = true;
    p->epoch++;
  }
  p->wake.notify_all();
  p->active = active;
}
double AudioEngine::position() const { return p->pos; }
int AudioEngine::currentItem() const { return p->item; }
void AudioEngine::settings(const DspSettings &s, int normalization, double fade,
                           bool album, const QHash<QString, double> &levels) {
  std::lock_guard lock(p->mutex);
  p->dsp = s;
  p->norm = normalization;
  p->fade = fade;
  p->albumGapless = album;
  p->albumLevels = levels;
}
void AudioEngine::setAB(double a, double b) {
  p->abA = a;
  p->abB = b;
}
void AudioEngine::measured(const Track &track) {
  std::lock_guard lock(p->mutex);
  p->measurements[track.path] = track;
}
void AudioEngine::stopAfter(int i) {
  if (p->stopIndex.exchange(i) == i)
    return;
  if (p->item >= 0)
    seek(p->pos);
}
QVector<AudioEvent> AudioEngine::events() {
  QVector<AudioEvent> events;
  while (true) {
    auto r = p->er.load(), w = p->ew.load(std::memory_order_acquire);
    if (r == w)
      break;
    events << p->eventRing[r % Impl::eventCapacity];
    p->er.store(r + 1, std::memory_order_release);
  }
  return events;
}
QString AudioEngine::takeError() {
  std::lock_guard lock(p->mutex);
  return std::exchange(p->error, QString());
}
quint64 AudioEngine::underruns() const { return p->underflows; }
float AudioEngine::energy() const { return p->level; }
std::array<float, 3> AudioEngine::visualFeatures() const {
  return {p->bass.load(), p->treble.load(), p->transient.load()};
}
bool AudioEngine::deviceLost() const { return p->lost; }
int AudioEngine::sampleRate() const { return p->rate; }
QString AudioEngine::outputDescription() const {
  return QString("%1 Hz · stereo · 32-bit float").arg(p->rate);
}
void AudioEngine::render(float *out, size_t frames) { p->output(out, frames); }
size_t AudioEngine::bufferedFrames() const {
  return p->write.load(std::memory_order_acquire) -
         p->read.load(std::memory_order_acquire);
}
bool AudioEngine::decodingFinished() const { return p->done.load(); }
} // namespace gene
