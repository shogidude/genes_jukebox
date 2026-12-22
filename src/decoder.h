// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "safe_file.h"
#include <memory>
#include <vector>
namespace gene {
class Decoder {
public:
  explicit Decoder(const QString &,
                   const std::optional<Identity> &expected = {},
                   int outputRate = 48000, std::atomic_bool *cancel = nullptr);
  ~Decoder();
  Decoder(const Decoder &) = delete;
  Track metadata() const;
  size_t read(float *stereo, size_t frames);
  void seek(double seconds);
  double position() const;
  bool eof() const;
  int outputRate() const;
  static QString buildConfiguration();

private:
  struct Impl;
  std::unique_ptr<Impl> p;
};
struct Measurement {
  double loudness = 0, peak = 0;
  bool valid = false;
};
Measurement measure(Decoder &, std::atomic_bool *cancel = nullptr);
} // namespace gene
