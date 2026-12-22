// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "types.h"
namespace gene {
class SafeFile {
public:
  explicit SafeFile(const QString &path,
                    const std::optional<Identity> &expected = {},
                    bool directory = false);
  ~SafeFile();
  SafeFile(const SafeFile &) = delete;
  SafeFile &operator=(const SafeFile &) = delete;
  int fd() const { return descriptor; }
  Identity identity() const;
  qint64 read(char *, qint64);
  qint64 seek(qint64, int);
  static Identity inspect(const QString &, bool directory = false);
  static bool equalFiles(const QString &, const Identity &, const QString &,
                         const Identity &, std::atomic_bool *cancel = nullptr);

private:
  int descriptor = -1;
};
void writeNewFile(const QString &path, const QByteArray &data,
                  bool confirmedOverwrite = false);
void createPrivateDirectory(const QString &absolutePath);
} // namespace gene
