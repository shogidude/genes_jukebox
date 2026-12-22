// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "decoder.h"
#include "library.h"
#include <functional>
namespace gene {
class Scanner {
public:
  static QVector<ScanItem>
  scan(const QVector<ScanRoot> &, const QHash<QString, Track> &known,
       std::atomic_bool &,
       std::function<void(int, const QString &)> progress = {});
};
} // namespace gene
