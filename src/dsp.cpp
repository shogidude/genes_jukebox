// SPDX-License-Identifier: Apache-2.0
#include "dsp.h"
#include <cmath>
#include <numbers>
namespace gene {
PeakProtector::PeakProtector(int rate)
    : release(1 - std::exp(-1.0 / (rate * .15))) {
  for (int tap = 0; tap < 49; ++tap) {
    double x = (tap - 24) / 4.0;
    double sinc =
        x == 0 ? 1 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
    coefficients[tap % 4][tap / 4] =
        std::abs(sinc * .5 * (1 - std::cos(2 * std::numbers::pi * tap / 48)));
  }
}
std::array<float, 2> PeakProtector::push(float left, float right) {
  samples[cursor] = {std::isfinite(left) ? left : 0.0f,
                     std::isfinite(right) ? right : 0.0f};
  int center = (cursor + 25 - latency) % 25;
  double boundMax = 0;
  for (const auto &phase : coefficients)
    for (int channel = 0; channel < 2; ++channel) {
      double bound = 0;
      for (int k = 0; k <= latency; ++k)
        bound += phase[k] * std::abs(samples[(cursor - k + 25) % 25][channel]);
      boundMax = std::max(boundMax, bound);
    }
  envelopes[envelopeCursor] = boundMax;
  envelopeCursor = (envelopeCursor + 1) % 13;
  double envelope = *std::max_element(envelopes.begin(), envelopes.end());
  constexpr double ceiling = .8912509381337456;
  double target = envelope > ceiling ? ceiling / envelope : 1;
  gain = target < gain ? target : gain + (target - gain) * release;
  auto output = std::array<float, 2>{float(samples[center][0] * gain),
                                     float(samples[center][1] * gain)};
  cursor = (cursor + 1) % 25;
  return output;
}
QJsonObject DspSettings::json() const {
  QJsonArray b;
  for (double v : bands)
    b << v;
  return {
      {"bypass", bypass}, {"preamp", preamp}, {"volume", volume}, {"bands", b}};
}
DspSettings DspSettings::fromJson(const QJsonObject &o) {
  DspSettings d;
  d.bypass = o["bypass"].toBool(true);
  d.preamp = std::clamp(o["preamp"].toDouble(), -24.0, 12.0);
  d.volume = std::clamp(o["volume"].toDouble(0.7), 0.0, 1.0);
  auto a = o["bands"].toArray();
  for (int i = 0; i < 10 && i < a.size(); ++i)
    d.bands[i] = std::clamp(a[i].toDouble(), -12.0, 12.0);
  return d;
}
Dsp::Dsp(int r) : rate(r) {
  settings(config);
  reset();
}
void Dsp::settings(const DspSettings &s) {
  config = s;
  targetGain = s.volume * std::pow(10.0, (s.bypass ? 0 : s.preamp) / 20);
  for (int i = 0; i < 10; ++i) {
    if (s.bypass || s.bands[i] == 0) {
      target[i] = Band{};
      continue;
    }
    double A = std::pow(10.0, (s.bypass ? 0 : s.bands[i]) / 40),
           w = 2 * std::numbers::pi * std::min(frequencies[i], rate * 0.45) /
               rate,
           alpha = sin(w) / (2 * 1.41421356237), a0 = 1 + alpha / A;
    target[i].b0 = (1 + alpha * A) / a0;
    target[i].b1 = -2 * cos(w) / a0;
    target[i].b2 = (1 - alpha * A) / a0;
    target[i].a1 = -2 * cos(w) / a0;
    target[i].a2 = (1 - alpha / A) / a0;
  }
}
void Dsp::reset() {
  bands = target;
  for (auto &b : bands) {
    std::fill(std::begin(b.z1), std::end(b.z1), 0);
    std::fill(std::begin(b.z2), std::end(b.z2), 0);
  }
  gain = targetGain;
}
void Dsp::process(float *pcm, size_t frames) {
  constexpr double ceiling = 0.8912509381337456;
  const double smooth = 1 - std::exp(-1.0 / (rate * 0.01));
  for (size_t f = 0; f < frames; ++f) {
    gain += (targetGain - gain) * smooth;
    for (int i = 0; i < 10; ++i) {
      auto &b = bands[i];
      auto &t = target[i];
      b.b0 += (t.b0 - b.b0) * smooth;
      b.b1 += (t.b1 - b.b1) * smooth;
      b.b2 += (t.b2 - b.b2) * smooth;
      b.a1 += (t.a1 - b.a1) * smooth;
      b.a2 += (t.a2 - b.a2) * smooth;
    }
    for (int c = 0; c < 2; ++c) {
      double x = pcm[f * 2 + c];
      if (!std::isfinite(x))
        x = 0;
      for (auto &b : bands) {
        double y = b.b0 * x + b.z1[c];
        b.z1[c] = b.b1 * x - b.a1 * y + b.z2[c];
        b.z2[c] = b.b2 * x - b.a2 * y;
        x = y;
      }
      x *= gain;
      pcm[f * 2 + c] = float(std::clamp(x, -ceiling, ceiling));
    }
  }
}
void Dsp::crossfade(float *out, const float *a, const float *b, size_t frames,
                    size_t start, size_t total) {
  for (size_t i = 0; i < frames; ++i) {
    double f = total <= 1 ? 1 : double(start + i) / (total - 1);
    f = std::clamp(f, 0.0, 1.0);
    double ga = cos(f * std::numbers::pi / 2),
           gb = sin(f * std::numbers::pi / 2);
    for (int c = 0; c < 2; ++c)
      out[i * 2 + c] = float(a[i * 2 + c] * ga + b[i * 2 + c] * gb);
  }
}
double Dsp::normalization(const Track &t, int mode, double album) {
  if (!mode)
    return 1;
  double db = 0;
  if (mode == 2 && t.albumGain)
    db = *t.albumGain;
  else if (mode == 2 && std::isfinite(album))
    db = -18 - album;
  else if (t.trackGain)
    db = *t.trackGain;
  else if (t.loudness && std::isfinite(*t.loudness))
    db = -18 - *t.loudness;
  else
    return 1;
  double gain = std::pow(10.0, std::clamp(db, -60.0, 30.0) / 20);
  if (!(mode == 2 && (t.albumGain || std::isfinite(album))) && t.peak &&
      *t.peak > 0)
    gain = std::min(gain, 0.8912509381337456 / *t.peak);
  return gain;
}
} // namespace gene
