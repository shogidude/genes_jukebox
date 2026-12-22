// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "decoder.h"
#include "dsp.h"
#include "queue.h"
#include <memory>
namespace gene {
struct AudioEvent {
  int item = -1;
  double listened = 0, position = 0;
  bool ended = false;
};
class AudioEngine {
public:
  explicit AudioEngine(bool testSink = false, int rate = 48000);
  ~AudioEngine();
  QStringList devices();
  void
  checkDevice(); // Called on the UI thread; enumeration never runs on audio.
  void requireDeviceSelection();
  void chooseDevice(int index); // -1 pins the current default. A default change
                                // requires explicit selection; always paused.
  void load(const QVector<QueueEntry> &plan, double position = 0);
  void play();
  void pause();
  bool playing() const;
  void seek(double);
  double position() const;
  int currentItem() const;
  void settings(const DspSettings &, int normalization, double fadeSeconds,
                bool albumGapless = true,
                const QHash<QString, double> &albumLoudness = {});
  void setAB(double a, double b);
  void measured(const Track &);
  void stopAfter(int planIndex);
  QVector<AudioEvent> events();
  QString takeError();
  quint64 underruns() const;
  float energy() const;
  std::array<float, 3> visualFeatures() const;
  bool deviceLost() const;
  int sampleRate() const;
  size_t bufferedFrames() const;
  bool decodingFinished() const;
  QString outputDescription() const;
  void render(float *, size_t frames); // The same production callback path,
                                       // also used by deterministic tests.
private:
  struct Impl;
  std::unique_ptr<Impl> p;
};
} // namespace gene
