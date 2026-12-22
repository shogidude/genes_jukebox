// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "types.h"
#include <array>
namespace gene {
// A conservative 4x, 49-tap reconstruction envelope. Twelve frames of
// lookahead keep every contributing sample below the same peak budget.
class PeakProtector {
public:
  explicit PeakProtector(int rate = 48000);
  std::array<float, 2> push(float left, float right);
  static constexpr int latency = 12;

private:
  std::array<std::array<double, 2>, 25> samples{};
  std::array<std::array<double, 13>, 4> coefficients{};
  std::array<double, 13> envelopes{};
  int cursor = 0, envelopeCursor = 0;
  double gain = 1, release;
};
struct DspSettings {
  bool bypass = true;
  double preamp = 0, volume = 0.7;
  std::array<double, 10> bands{};
  QJsonObject json() const;
  static DspSettings fromJson(const QJsonObject &);
};
class Dsp {
public:
  static constexpr std::array<double, 10> frequencies = {
      31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
  explicit Dsp(int sampleRate = 48000);
  void settings(const DspSettings &);
  void reset();
  void process(float *, size_t frames);
  static void crossfade(float *out, const float *a, const float *b,
                        size_t frames, size_t start, size_t total);
  static double normalization(
      const Track &, int mode,
      double albumLoudness = std::numeric_limits<double>::quiet_NaN());

private:
  struct Band {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2]{}, z2[2]{};
  };
  int rate;
  std::array<Band, 10> bands, target;
  DspSettings config;
  double gain = 0.7, targetGain = 0.7;
};
} // namespace gene
