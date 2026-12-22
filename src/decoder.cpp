// SPDX-License-Identifier: Apache-2.0
#include "decoder.h"
#include <QImageReader>
#include <cmath>
#include <ebur128.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}
namespace gene {
static QString avError(int n) {
  char s[AV_ERROR_MAX_STRING_SIZE];
  av_strerror(n, s, sizeof(s));
  return QString::fromUtf8(s);
}
struct Decoder::Impl {
  SafeFile file;
  AVFormatContext *fmt = nullptr;
  AVIOContext *io = nullptr;
  AVCodecContext *codec = nullptr;
  AVPacket *packet = nullptr;
  AVFrame *frame = nullptr;
  SwrContext *swr = nullptr;
  Track meta;
  int stream = -1, rate;
  bool inputEnd = false, drained = false, resampled = false;
  std::vector<float> pending;
  size_t offset = 0;
  double pos = 0, target = -1;
  qint64 discard = 0;
  std::atomic_bool *cancel;
  qint64 deadline = 0;
  Impl(const QString &path, const std::optional<Identity> &identity, int r,
       std::atomic_bool *c)
      : file(path, identity), rate(r), cancel(c) {
    meta.path = path;
    meta.identity = file.identity();
  }
  ~Impl() {
    if (swr)
      swr_free(&swr);
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codec);
    if (fmt)
      avformat_close_input(&fmt);
    if (io) {
      av_freep(&io->buffer);
      avio_context_free(&io);
    }
  }
  static int read(void *o, uint8_t *b, int n) {
    auto p = static_cast<Impl *>(o);
    if (p->cancel && *p->cancel)
      return AVERROR_EXIT;
    auto r = p->file.read(reinterpret_cast<char *>(b), n);
    return r == 0 ? AVERROR_EOF : r < 0 ? AVERROR(EIO) : int(r);
  }
  static int64_t seek(void *o, int64_t x, int w) {
    auto p = static_cast<Impl *>(o);
    if (w == AVSEEK_SIZE)
      return p->file.identity().size;
    return p->file.seek(x, w & ~AVSEEK_FORCE);
  }
  static int interrupt(void *o) {
    auto p = static_cast<Impl *>(o);
    return (p->cancel && *p->cancel) ||
           QDateTime::currentMSecsSinceEpoch() > p->deadline;
  }
  QString tag(const char *name) const {
    auto e = av_dict_get(fmt->streams[stream]->metadata, name, nullptr, 0);
    if (!e)
      e = av_dict_get(fmt->metadata, name, nullptr, 0);
    if (!e)
      return {};
    return QString::fromUtf8(e->value, qMin<size_t>(strlen(e->value), 16384));
  }
  void fillMetadata() {
    auto st = fmt->streams[stream];
    auto par = st->codecpar;
    meta.title = tag("title");
    if (meta.title.isEmpty())
      meta.title = QFileInfo(meta.path).completeBaseName();
    meta.originalTitle = meta.title;
    meta.artist = tag("artist");
    meta.albumArtist = tag("album_artist");
    if (meta.albumArtist.isEmpty())
      meta.albumArtist = tag("albumartist");
    meta.album = tag("album");
    meta.genre = tag("genre");
    meta.edition = tag("edition");
    meta.credits = tag("performer");
    auto n = tag("track").split('/');
    meta.track = n.value(0).toInt();
    meta.trackTotal = n.value(1).toInt();
    n = tag("disc").split('/');
    meta.disc = n.value(0).toInt();
    meta.discTotal = n.value(1).toInt();
    meta.year = tag("date").left(4).toInt();
    if (!meta.year)
      meta.year = tag("year").left(4).toInt();
    meta.originalYear = tag("originaldate").left(4).toInt();
    meta.format = QString::fromUtf8(fmt->iformat->name);
    meta.codec = QString::fromUtf8(avcodec_get_name(par->codec_id));
    meta.rate = par->sample_rate;
    meta.channels = par->ch_layout.nb_channels;
    meta.bits = par->bits_per_raw_sample ? par->bits_per_raw_sample
                                         : par->bits_per_coded_sample;
    meta.bitrate = int(par->bit_rate ? par->bit_rate : fmt->bit_rate);
    if (st->duration != AV_NOPTS_VALUE)
      meta.duration = st->duration * av_q2d(st->time_base);
    else if (fmt->duration != AV_NOPTS_VALUE)
      meta.duration = double(fmt->duration) / AV_TIME_BASE;
    if (!std::isfinite(meta.duration) || meta.duration < 0 ||
        meta.duration > 7 * 86400)
      meta.duration = 0;
    bool ok = false;
    double rg = tag("replaygain_track_gain").section(' ', 0, 0).toDouble(&ok);
    if (ok && std::isfinite(rg) && std::abs(rg) <= 60)
      meta.trackGain = rg;
    rg = tag("replaygain_album_gain").section(' ', 0, 0).toDouble(&ok);
    if (ok && std::isfinite(rg) && std::abs(rg) <= 60)
      meta.albumGain = rg;
    if (!meta.trackGain) {
      rg = tag("r128_track_gain").toDouble(&ok);
      if (ok && std::abs(rg) < 15360)
        meta.trackGain = rg / 256 + 5;
    }
    meta.releaseKey = releaseIdentity(meta);
    for (unsigned i = 0; i < fmt->nb_streams; ++i) {
      auto &a = fmt->streams[i]->attached_pic;
      if (a.size > 0 && a.size <= 8 * 1024 * 1024) {
        QByteArray bytes(reinterpret_cast<char *>(a.data), a.size);
        QBuffer buf(&bytes);
        buf.open(QIODevice::ReadOnly);
        QImageReader reader(&buf);
        auto sz = reader.size();
        if (sz.isValid() && sz.width() <= 4096 && sz.height() <= 4096 &&
            qint64(sz.width()) * sz.height() <= 16777216) {
          reader.setScaledSize(sz.scaled(512, 512, Qt::KeepAspectRatio));
          auto img = reader.read();
          if (!img.isNull()) {
            QBuffer out(&meta.artwork);
            out.open(QIODevice::WriteOnly);
            img.save(&out, "PNG");
          }
        }
        break;
      }
    }
  }
  bool decode() {
    deadline = QDateTime::currentMSecsSinceEpoch() + 5000;
    while (!drained) {
      int result = avcodec_receive_frame(codec, frame);
      if (result == 0) {
        if (frame->nb_samples < 0 || frame->nb_samples > 1048576)
          throw Error("Audio frame exceeds safety limit.");
        int capacity = int(av_rescale_rnd(
            swr_get_delay(swr, codec->sample_rate) + frame->nb_samples, rate,
            codec->sample_rate, AV_ROUND_UP));
        if (capacity > rate * 4)
          throw Error("Decoded frame exceeds buffer limit.");
        pending.resize(size_t(capacity) * 2);
        uint8_t *out = reinterpret_cast<uint8_t *>(pending.data());
        int n = swr_convert(swr, &out, capacity,
                            const_cast<const uint8_t **>(frame->extended_data),
                            frame->nb_samples);
        if (n < 0)
          throw Error(avError(n));
        pending.resize(size_t(n) * 2);
        offset = 0;
        if (discard > 0) {
          auto skipped = std::min<qint64>(discard, n);
          offset = size_t(skipped) * 2;
          discard -= skipped;
        } else if (target >= 0) {
          double start = frame->best_effort_timestamp == AV_NOPTS_VALUE
                             ? pos
                             : frame->best_effort_timestamp *
                                   av_q2d(fmt->streams[stream]->time_base);
          auto st = fmt->streams[stream];
          if (st->start_time != AV_NOPTS_VALUE)
            start -= st->start_time * av_q2d(st->time_base);
          offset = size_t(std::clamp(qRound64((target - start) * rate), 0LL,
                                     qint64(n))) *
                   2;
          if (offset < pending.size()) {
            pos = target;
            target = -1;
          }
        }
        av_frame_unref(frame);
        if (offset < pending.size())
          return true;
        continue;
      }
      if (result == AVERROR_EOF) {
        drained = true;
        break;
      }
      if (result != AVERROR(EAGAIN))
        throw Error("Decoder: " + avError(result));
      if (inputEnd) {
        avcodec_send_packet(codec, nullptr);
        continue;
      }
      do {
        av_packet_unref(packet);
        result = av_read_frame(fmt, packet);
      } while (result >= 0 && packet->stream_index != stream);
      if (result == AVERROR_EOF) {
        inputEnd = true;
        avcodec_send_packet(codec, nullptr);
      } else if (result < 0)
        throw Error("Read failed: " + avError(result));
      else {
        result = avcodec_send_packet(codec, packet);
        if (result < 0 && result != AVERROR(EAGAIN))
          throw Error("Invalid audio packet: " + avError(result));
      }
    }
    if (!resampled) {
      int capacity = int(swr_get_delay(swr, rate)) + 32;
      pending.resize(size_t(capacity) * 2);
      uint8_t *out = reinterpret_cast<uint8_t *>(pending.data());
      int n = swr_convert(swr, &out, capacity, nullptr, 0);
      if (n < 0)
        throw Error(avError(n));
      pending.resize(size_t(n) * 2);
      offset = 0;
      resampled = true;
      return n > 0;
    }
    return false;
  }
};
Decoder::Decoder(const QString &path, const std::optional<Identity> &expected,
                 int rate, std::atomic_bool *cancel)
    : p(std::make_unique<Impl>(path, expected, rate, cancel)) {
  static std::once_flag once;
  std::call_once(once, [] {
    av_max_alloc(64 * 1024 * 1024);
    av_log_set_level(AV_LOG_QUIET);
    QImageReader::setAllocationLimit(64);
  });
  if (rate < 8000 || rate > 192000)
    throw Error("Unsupported output sample rate.");
  p->fmt = avformat_alloc_context();
  if (!p->fmt)
    throw Error("Cannot allocate decoder.");
  p->io =
      avio_alloc_context(static_cast<unsigned char *>(av_malloc(32768)), 32768,
                         0, p.get(), Impl::read, nullptr, Impl::seek);
  if (!p->io)
    throw Error("Cannot allocate input buffer.");
  p->fmt->pb = p->io;
  p->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
  p->fmt->probesize = 1024 * 1024;
  p->fmt->max_analyze_duration = 3 * AV_TIME_BASE;
  p->fmt->max_streams = 16;
  p->fmt->interrupt_callback = {Impl::interrupt, p.get()};
  p->deadline = QDateTime::currentMSecsSinceEpoch() + 5000;
  p->fmt->io_open = [](AVFormatContext *, AVIOContext **, const char *, int,
                       AVDictionary **) { return AVERROR(EPERM); };
  AVDictionary *options = nullptr;
  av_dict_set(&options, "protocol_whitelist", "", 0);
  av_dict_set(&options, "format_whitelist",
              "mp3,ogg,flac,wav,aiff,mov,aac,matroska,webm,wv,ape,asf,mpc,mpc8,"
              "tta,caf,mp2,dsf,iff",
              0);
  int r = avformat_open_input(&p->fmt, nullptr, nullptr, &options);
  av_dict_free(&options);
  if (r < 0)
    throw Error("Unsupported, damaged, or nonlocal media: " + avError(r));
  r = avformat_find_stream_info(p->fmt, nullptr);
  if (r < 0)
    throw Error("Cannot read audio information: " + avError(r));
  const AVCodec *decoder = nullptr;
  p->stream =
      av_find_best_stream(p->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
  if (p->stream < 0)
    throw Error("No supported audio stream.");
  auto par = p->fmt->streams[p->stream]->codecpar;
  if (par->sample_rate < 8000 || par->sample_rate > 192000 ||
      par->ch_layout.nb_channels > 32 || par->ch_layout.nb_channels < 1)
    throw Error("Unsupported sample rate or channel count.");
  p->codec = avcodec_alloc_context3(decoder);
  avcodec_parameters_to_context(p->codec, par);
  p->codec->thread_count = 1;
  r = avcodec_open2(p->codec, decoder, nullptr);
  if (r < 0)
    throw Error("Cannot decode: " + avError(r));
  AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
  r = swr_alloc_set_opts2(&p->swr, &stereo, AV_SAMPLE_FMT_FLT, rate,
                          &p->codec->ch_layout, p->codec->sample_fmt,
                          p->codec->sample_rate, 0, nullptr);
  if (r < 0 || swr_init(p->swr) < 0)
    throw Error("Cannot resample audio.");
  p->packet = av_packet_alloc();
  p->frame = av_frame_alloc();
  p->fillMetadata();
  if (p->file.identity() != p->meta.identity)
    throw Error("File changed during inspection.");
}
Decoder::~Decoder() = default;
Track Decoder::metadata() const { return p->meta; }
size_t Decoder::read(float *out, size_t frames) {
  size_t n = 0;
  while (n < frames) {
    if (p->offset >= p->pending.size() && !p->decode())
      break;
    size_t count = std::min(frames - n, (p->pending.size() - p->offset) / 2);
    memcpy(out + n * 2, p->pending.data() + p->offset,
           count * 2 * sizeof(float));
    p->offset += count * 2;
    n += count;
    p->pos += double(count) / p->rate;
  }
  return n;
}
void Decoder::seek(double sec) {
  sec = std::max(0.0, sec);
  bool sequential = p->meta.format == "ogg" && p->meta.codec == "flac";
  auto s = p->fmt->streams[p->stream];
  double preroll = p->meta.codec == "mp3" ? 0.5 : 0;
  int64_t ts = qRound64(std::max(0.0, sec - preroll) / av_q2d(s->time_base));
  if (s->start_time != AV_NOPTS_VALUE)
    ts += s->start_time;
  p->deadline = QDateTime::currentMSecsSinceEpoch() + 5000;
  int r = sequential ? -1
                     : avformat_seek_file(p->fmt, p->stream, INT64_MIN, ts, ts,
                                          AVSEEK_FLAG_BACKWARD);
  if (r < 0) {
    // Some local containers have no usable index near their first frame. Reopen
    // the same approved file and discard decoded samples up to the target.
    auto replacement = std::make_unique<Decoder>(p->meta.path, p->meta.identity,
                                                 p->rate, p->cancel);
    p = std::move(replacement->p);
    sequential = true;
  }
  avcodec_flush_buffers(p->codec);
  swr_close(p->swr);
  if (swr_init(p->swr) < 0)
    throw Error("Resampler reset failed.");
  p->pending.clear();
  p->offset = 0;
  p->inputEnd = p->drained = p->resampled = false;
  p->pos = sec;
  p->target = sequential ? -1 : sec;
  p->discard = sequential ? qRound64(sec * p->rate) : 0;
}
double Decoder::position() const { return p->pos; }
bool Decoder::eof() const {
  return p->drained && p->resampled && p->offset >= p->pending.size();
}
int Decoder::outputRate() const { return p->rate; }
QString Decoder::buildConfiguration() {
  return QString::fromUtf8(avcodec_configuration());
}
Measurement measure(Decoder &d, std::atomic_bool *cancel) {
  auto state =
      ebur128_init(2, d.outputRate(), EBUR128_MODE_I | EBUR128_MODE_TRUE_PEAK);
  if (!state)
    throw Error("Cannot allocate loudness meter.");
  std::unique_ptr<ebur128_state, void (*)(ebur128_state *)> guard(
      state, [](auto *p) { ebur128_destroy(&p); });
  std::array<float, 8192> buf;
  while (true) {
    if (cancel && *cancel)
      throw Error("Measurement canceled.");
    auto n = d.read(buf.data(), 4096);
    if (!n)
      break;
    ebur128_add_frames_float(state, buf.data(), n);
  }
  double l = 0, a = 0, b = 0;
  ebur128_loudness_global(state, &l);
  ebur128_true_peak(state, 0, &a);
  ebur128_true_peak(state, 1, &b);
  return {l, std::max(a, b), std::isfinite(l) && std::max(a, b) > 0};
}
} // namespace gene
