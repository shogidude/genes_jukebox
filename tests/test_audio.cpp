// SPDX-License-Identifier: Apache-2.0
#include "audio.h"
#include "decoder.h"
#include <QtTest>
#include <cmath>
#include <ebur128.h>
#include <numbers>
using namespace gene;
static QString fixture(QString n) {
  return qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" + n;
}
static std::vector<float> decode(QString n, int rate = 48000, double seek = 0) {
  Decoder d(fixture(n), {}, rate);
  if (seek)
    d.seek(seek);
  std::vector<float> out;
  std::array<float, 8192> b;
  while (auto frames = d.read(b.data(), 4096))
    out.insert(out.end(), b.begin(), b.begin() + frames * 2);
  return out;
}
static double rms(const std::vector<float> &v) {
  double sum = 0;
  for (auto f : v)
    sum += double(f) * f;
  return v.empty() ? 0 : sqrt(sum / v.size());
}
static double tone(const std::vector<float> &v, double hz, int rate = 48000,
                   double at = .5) {
  size_t start = size_t(at * rate),
         n = std::min<size_t>(4800, v.size() / 2 - start);
  double a = 0, b = 0;
  for (size_t i = 0; i < n; ++i) {
    double phase = 2 * std::numbers::pi * hz * i / rate;
    a += v[(start + i) * 2] * sin(phase);
    b += v[(start + i) * 2] * cos(phase);
  }
  return 2 * sqrt(a * a + b * b) / n;
}
class AudioTests : public QObject {
  Q_OBJECT
  QJsonArray results;
private slots:
  void queuedResumeOffsets() {
    Decoder a(fixture("native.flac")), b(fixture("vorbis.ogg"));
    AudioEngine engine(true);
    DspSettings settings;
    settings.volume = 1;
    engine.settings(
        settings, 0,
        1.0); // A resume offset suppresses crossfade for that boundary.
    engine.load({{"first", a.metadata()}, {"resumed", b.metadata(), 1.25}},
                2.5);
    QTRY_VERIFY_WITH_TIMEOUT(engine.bufferedFrames() > 4096, 5000);
    engine.play();
    QMap<int, double> listened, firstPosition;
    QSet<int> ended;
    std::array<float, 2048> block;
    QElapsedTimer timer;
    timer.start();
    while (engine.playing() && timer.elapsed() < 5000) {
      if (engine.bufferedFrames() >= 1024 || engine.decodingFinished())
        engine.render(block.data(), 1024);
      for (auto event : engine.events()) {
        listened[event.item] += event.listened;
        if (!firstPosition.contains(event.item))
          firstPosition[event.item] = event.position;
        if (event.ended)
          ended.insert(event.item);
      }
      QTest::qWait(1);
    }
    QVERIFY(!engine.playing());
    QVERIFY(engine.takeError().isEmpty());
    QVERIFY(std::abs(listened[0] - .5) < .001);
    QVERIFY(std::abs(listened[1] - 1.75) < .001);
    QVERIFY(firstPosition[0] >= 2.5);
    QVERIFY(firstPosition[1] >= 1.25 && firstPosition[1] < 1.3);
    QCOMPARE(ended, QSet<int>({0, 1}));
    QCOMPARE(engine.underruns(), quint64(0));
  }
  void matrix_data() {
    QTest::addColumn<QString>("name");
    for (auto n : {"mp3-cbr.mp3",       "mp3-vbr.mp3",       "vorbis.ogg",
                   "opus.opus",         "native.flac",       "ogg-flac.oga",
                   "integer.wav",       "float.wav",         "pcm.aiff",
                   "pcm.aifc",          "aac.m4a",           "adts.aac",
                   "alac.m4a",          "webm-opus.webm",    "webm-vorbis.webm",
                   "matroska-flac.mka", "matroska-opus.mka", "mono-mp3.mp3",
                   "mono-vorbis.ogg",   "mono-opus.opus",    "hires.flac",
                   "hires-alac.m4a",    "misleading.mp3",    "wavpack.wv",
                   "wma.wma",           "tta.tta",           "pcm.caf",
                   "layer2.mp2",        "he-aac.m4a",        "art.flac",
                   "oversized-art.flac"})
      QTest::newRow(n) << QString(n);
  }
  void matrix() {
    QFETCH(QString, name);
    Decoder d(fixture(name));
    auto t = d.metadata();
    auto pcm = decode(name);
    QVERIFY(!pcm.empty());
    double duration = pcm.size() / 2.0 / 48000;
    QVERIFY2(
        std::abs(duration - 3) < .15,
        qPrintable(QString("%1 decoded duration %2").arg(name).arg(duration)));
    if (QStringList{"mp3-cbr.mp3", "mp3-vbr.mp3", "vorbis.ogg", "opus.opus",
                    "aac.m4a", "he-aac.m4a"}
            .contains(name))
      QCOMPARE(pcm.size() / 2, size_t(144000));
    if (QStringList{"mp3-cbr.mp3", "mp3-vbr.mp3", "vorbis.ogg", "opus.opus",
                    "native.flac", "aac.m4a", "alac.m4a"}
            .contains(name)) {
      QCOMPARE(t.title, QString::fromUtf8("Café at Dawn"));
      QCOMPARE(t.artist, QString("The Example Quartet"));
    }
    QVERIFY(rms(pcm) > .05 && rms(pcm) < .2);
    for (auto x : pcm)
      QVERIFY(std::isfinite(x));
    QVERIFY2(tone(pcm, 440) > .04, qPrintable(name + " missing first marker"));
    QVERIFY2(tone(pcm, 550, 48000, 1.5) > .04,
             qPrintable(name + " missing middle marker"));
    QVERIFY2(tone(pcm, 660, 48000, 2.5) > .04,
             qPrintable(name + " missing final marker"));
    for (double at : {.05, 1.5, 2.8}) {
      auto seeked = decode(name, 48000, at);
      QVERIFY(!seeked.empty());
      double left = seeked.size() / 2.0 / 48000;
      QVERIFY2(std::abs(left - (duration - at)) < .15,
               qPrintable(QString("%1 seek %2 remaining %3 expected %4")
                              .arg(name)
                              .arg(at)
                              .arg(left)
                              .arg(duration - at)));
      QVERIFY(rms(seeked) > .04);
    }
    if (!name.endsWith(".aac") && !name.endsWith(".aifc") &&
        !name.endsWith(".mp2"))
      QVERIFY2(!t.title.isEmpty(), qPrintable(name));
    results << QJsonObject{
        {"file", name},         {"frames", qint64(pcm.size() / 2)},
        {"duration", duration}, {"rms", rms(pcm)},
        {"sourceRate", t.rate}, {"channels", t.channels},
        {"codec", t.codec},     {"seekStartMiddleEnd", "passed"}};
  }
  void exactPcmAndGapless() {
    auto full = decode("continuous.wav"), first = decode("part1.wav"),
         second = decode("part2.wav");
    first.insert(first.end(), second.begin(), second.end());
    QCOMPARE(first.size(), full.size());
    QVERIFY(first == full);
    AudioEngine audio(true);
    DspSettings s;
    s.volume = 1;
    s.bypass = true;
    audio.settings(s, 0, 0);
    QVector<QueueEntry> plan;
    for (auto n : {"part1.wav", "part2.wav"}) {
      Decoder d(fixture(n));
      plan << QueueEntry{QString(n), d.metadata()};
    }
    audio.load(plan);
    QTRY_VERIFY_WITH_TIMEOUT(audio.bufferedFrames() > 0, 5000);
    audio.play();
    std::vector<float> capture;
    std::array<float, 2048> b;
    QElapsedTimer timeout;
    timeout.start();
    while (timeout.elapsed() < 10000) {
      size_t n = std::min<size_t>(1024, audio.bufferedFrames());
      if (n) {
        audio.render(b.data(), n);
        capture.insert(capture.end(), b.begin(), b.begin() + n * 2);
      } else if (audio.decodingFinished())
        break;
      else
        QTest::qWait(1);
    }
    QVERIFY(audio.takeError().isEmpty());
    QCOMPARE(capture.size(), full.size());
    double maxDiff = 0;
    for (size_t i = 0; i < full.size(); ++i)
      maxDiff = std::max(maxDiff, double(std::abs(full[i] - capture[i])));
    QVERIFY2(maxDiff < 1e-7, qPrintable(QString::number(maxDiff)));
    QCOMPARE(audio.underruns(), quint64(0));
    results << QJsonObject{{"test", "production gapless PCM sink"},
                           {"frames", qint64(capture.size() / 2)},
                           {"maxDifference", maxDiff},
                           {"underruns", qint64(audio.underruns())}};
  }
  void pauseResumeAndSeek() {
    AudioEngine audio(true);
    DspSettings s;
    s.volume = 1;
    audio.settings(s, 0, 0);
    Decoder d(fixture("opus.opus"));
    audio.load({{"opus", d.metadata()}});
    QTRY_VERIFY_WITH_TIMEOUT(audio.bufferedFrames() > 4096, 5000);
    std::array<float, 2048> b;
    audio.play();
    audio.render(b.data(), 1024);
    double pos = audio.position();
    QVERIFY(pos > 0);
    audio.pause();
    audio.render(b.data(), 1024);
    QCOMPARE(audio.position(), pos);
    for (float f : b)
      QCOMPARE(f, 0.0f);
    audio.play();
    audio.render(b.data(), 1024);
    QVERIFY(audio.position() > pos);
    audio.seek(1.5);
    QTest::qWait(100);
    audio.render(b.data(), 1024);
    QVERIFY(audio.position() >= 1.5);
    QVERIFY(audio.position() < 1.55);
    QVERIFY(rms(std::vector<float>(b.begin(), b.end())) > .05);
  }
  void normalizationAndEq() {
    Decoder quiet(fixture("quiet.wav")), loud(fixture("loud.wav"));
    auto a = measure(quiet), b = measure(loud);
    QVERIFY(a.valid && b.valid);
    QVERIFY(std::abs((b.loudness - a.loudness) - 12.0412) < .05);
    Track ta, tb;
    ta.loudness = a.loudness;
    ta.peak = a.peak;
    tb.loudness = b.loudness;
    tb.peak = b.peak;
    double ga = Dsp::normalization(ta, 1), gb = Dsp::normalization(tb, 1);
    QVERIFY(std::abs((a.loudness + 20 * log10(ga)) -
                     (b.loudness + 20 * log10(gb))) < 1);
    double album =
        10 * log10((pow(10, a.loudness / 10) + pow(10, b.loudness / 10)) / 2);
    double aga = Dsp::normalization(ta, 2, album),
           agb = Dsp::normalization(tb, 2, album);
    QVERIFY(std::abs(20 * log10(aga / agb)) < 1);
    std::vector<float> signal(48000 * 2);
    for (int i = 0; i < 48000; ++i)
      signal[i * 2] = signal[i * 2 + 1] =
          float(.02 * sin(2 * std::numbers::pi * 1000 * i / 48000));
    auto original = signal;
    Dsp dsp;
    DspSettings settings;
    settings.volume = 1;
    settings.bypass = false;
    settings.bands[5] = 6;
    dsp.settings(settings);
    dsp.reset();
    dsp.process(signal.data(), 48000);
    double boost = 20 * log10(rms(signal) / rms(original));
    QVERIFY(std::abs(boost - 6) < .15);
    settings.bypass = true;
    dsp.settings(settings);
    dsp.reset();
    signal = original;
    dsp.process(signal.data(), 48000);
    QCOMPARE(signal, original);
    std::fill(signal.begin(), signal.end(), 5);
    dsp.process(signal.data(), 48000);
    for (float v : signal)
      QVERIFY(std::abs(v) <= .891251);
    Decoder silence(fixture("silence.wav"));
    QVERIFY(!measure(silence).valid);
    results << QJsonObject{
        {"test", "gain and EQ"},
        {"quietLUFS", a.loudness},
        {"loudLUFS", b.loudness},
        {"trackGainDifferenceLU",
         std::abs(a.loudness + 20 * log10(ga) - b.loudness - 20 * log10(gb))},
        {"albumRelativeErrorLU", std::abs(20 * log10(aga / agb))},
        {"eqCenterBoostDb", boost}};
  }
  void productionTransitionsAndBoundaries() {
    Decoder first(fixture("part1.wav")), second(fixture("part2.wav"));
    auto a = first.metadata(), b = second.metadata();
    a.album = "A";
    b.album = "B";
    a.releaseKey = "A";
    b.releaseKey = "B";
    auto capture = [&](Track x, Track y, double fade) {
      AudioEngine engine(true);
      DspSettings settings;
      settings.volume = 1;
      engine.settings(settings, 0, fade);
      engine.load({{"first", x}, {"second", y}});
      engine.play();
      std::vector<float> pcm;
      QElapsedTimer timer;
      timer.start();
      std::array<float, 2048> block;
      while (timer.elapsed() < 5000) {
        size_t frames = std::min<size_t>(1024, engine.bufferedFrames());
        if (frames >= 1024 || (frames && engine.decodingFinished())) {
          engine.render(block.data(), frames);
          pcm.insert(pcm.end(), block.begin(), block.begin() + frames * 2);
        } else if (engine.decodingFinished() && !frames)
          break;
        else
          QTest::qWait(1);
      }
      return pcm;
    };
    auto faded = capture(a, b, .5);
    QCOMPARE(faded.size(), size_t(48000 * 3.5 * 2));
    auto left = decode("part1.wav"), right = decode("part2.wav");
    std::vector<float> expected(left.begin(), left.end() - 48000);
    std::vector<float> overlap(48000);
    Dsp::crossfade(overlap.data(), left.data() + left.size() - 48000,
                   right.data(), 24000, 0, 24000);
    expected.insert(expected.end(), overlap.begin(), overlap.end());
    expected.insert(expected.end(), right.begin() + 48000, right.end());
    QCOMPARE(faded.size(), expected.size());
    double error = 0;
    for (size_t i = 0; i < faded.size(); ++i)
      error = std::max(error, double(std::abs(faded[i] - expected[i])));
    QVERIFY(error < 1e-6);
    b.album = a.album;
    b.releaseKey = a.releaseKey;
    a.disc = b.disc = 1;
    a.track = 1;
    b.track = 2;
    auto album = capture(a, b, 1);
    auto whole = decode("continuous.wav");
    QCOMPARE(album, whole);
    AudioEngine loop(true);
    DspSettings settings;
    settings.volume = 1;
    loop.settings(settings, 0, 0);
    loop.setAB(.2, .4);
    loop.load({{"loop", a}});
    QTRY_VERIFY_WITH_TIMEOUT(loop.bufferedFrames() > 4096, 5000);
    loop.play();
    std::array<float, 2048> block;
    for (int i = 0; i < 40; ++i) {
      QTRY_VERIFY_WITH_TIMEOUT(loop.bufferedFrames() >= 1024, 5000);
      loop.render(block.data(), 1024);
    }
    QVERIFY(loop.position() >= .2 && loop.position() <= .4 + .001);
    loop.pause();
    loop.requireDeviceSelection();
    QVERIFY_THROWS_EXCEPTION(Error, loop.play());
    QVERIFY(!loop.playing());
    loop.chooseDevice(-1);
    QVERIFY(!loop.deviceLost());
    QVERIFY(!loop.playing());
    results << QJsonObject{
        {"test", "production crossfade and consecutive album"},
        {"overlapSeconds", .5},
        {"fadedFrames", qint64(faded.size() / 2)},
        {"maxDifference", error},
        {"albumExact", true},
        {"ABRepeat", "passed"},
        {"deviceLossGuard", "simulated; explicit selection required"}};
  }
  void reconstructedPeakProtection() {
    PeakProtector limiter;
    std::vector<float> output;
    for (int i = 0; i < 48000 + 12; ++i) {
      float input = i < 48000 ? float((i % 4 < 2 ? 1 : -1) *
                                      (.3 + 1.8 * std::abs(std::sin(i * .001))))
                              : 0;
      auto frame = limiter.push(input, -input);
      if (i >= 12)
        output.insert(output.end(), frame.begin(), frame.end());
    }
    QCOMPARE(output.size(), size_t(96000));
    auto state = ebur128_init(2, 48000, EBUR128_MODE_TRUE_PEAK);
    QVERIFY(state);
    ebur128_add_frames_float(state, output.data(), output.size() / 2);
    std::array<float, 100> silence{};
    ebur128_add_frames_float(state, silence.data(), 50);
    double peak = 0;
    ebur128_true_peak(state, 0, &peak);
    ebur128_destroy(&state);
    QVERIFY2(peak <= .891251, qPrintable(QString::number(peak)));
    QVERIFY(peak > .3);
    results << QJsonObject{{"test", "4x reconstructed peak guard"},
                           {"peakDbTP", 20 * std::log10(peak)},
                           {"lookaheadFrames", 12},
                           {"preservedFrames", 48000}};
  }
  void fadeDuration() {
    std::vector<float> a(48000 * 2, .1), b(48000 * 2, .2), out(a.size());
    Dsp::crossfade(out.data(), a.data(), b.data(), 48000, 0, 48000);
    QCOMPARE(out.front(), a.front());
    QVERIFY(std::abs(out.back() - .2) < 1e-7);
    QVERIFY(std::abs(out[24000 * 2] - (.1 + .2) / sqrt(2)) < 1e-5);
  }
  void rateChannelsAndCorruption() {
    for (auto pair : {std::pair{"mono.wav", 48000},
                      {"source-96k.wav", 44100},
                      {"surround.wav", 48000}}) {
      auto pcm = decode(pair.first, pair.second);
      QCOMPARE(pcm.size() / 2, size_t(pair.second * 3));
      QVERIFY(rms(pcm) > .01);
    }
    QVERIFY_THROWS_EXCEPTION(Error, Decoder(fixture("manifest.mp3")));
    QVERIFY_THROWS_EXCEPTION(Error, Decoder(fixture("truncated.ogg")));
    QVERIFY_THROWS_EXCEPTION(Error, Decoder(fixture("external-reference.mov")));
    QVERIFY_THROWS_EXCEPTION(Error, Decoder(fixture("malformed-tags.mp3")));
    Decoder art(fixture("art.flac"));
    QVERIFY(!art.metadata().artwork.isEmpty());
    Decoder huge(fixture("oversized-art.flac"));
    QVERIFY(huge.metadata().artwork.isEmpty());
    QVERIFY(!Decoder::buildConfiguration().contains("--enable-gpl"));
    QVERIFY(Decoder::buildConfiguration().contains("--disable-network"));
  }
  void cleanupTestCase() {
    QFile f(qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
            "/audio-measurements.json");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(results).toJson());
  }
};
QTEST_GUILESS_MAIN(AudioTests)
#include "test_audio.moc"
