// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "safe_file.h"
#include <functional>
#include <memory>

namespace gene {
constexpr int CdSectorBytes = 2352, CdSectorFrames = 588, CdRate = 44100;
struct CdTrack {
  int number = 0, first = 0, sectors = 0, control = 0;
  bool supported() const { return !(control & 13); } // data, pre-emphasis, 4-channel
  QJsonObject json() const;
};
struct CdDisc {
  QVector<CdTrack> tracks;
  QJsonObject json() const;
  static CdDisc fromJson(const QJsonObject &);
  void validate() const;
};
struct CdDrive { QString id, name; };
class CdReader {
public:
  virtual ~CdReader() = default;
  virtual CdDisc disc() = 0;
  // Exactly count CD-DA sectors as little-endian signed 16-bit stereo PCM.
  virtual QByteArray read(int first, int count) = 0;
};
class CdBackend {
public:
  virtual ~CdBackend() = default;
  virtual QVector<CdDrive> drives() = 0;
  virtual std::unique_ptr<CdReader> open(const QString &id) = 0;
  virtual void eject(const QString &id) = 0;
};
std::unique_ptr<CdBackend> nativeCdBackend();
// Platform-independent bounded parsers are also exercised with synthetic TOCs.
CdDisc parseMacCdToc(const QByteArray &);
CdDisc cdDiscFromStarts(const QVector<CdTrack> &, int leadout);
QString ripFileName(int number, const QString &title, const QString &format);

// Owns only newly created private partial files, with inode-checked cleanup.
// The UI keeps this alive until the isolated worker exits (including cancellation).
class RipFiles {
public:
  RipFiles(const QString &folder, const QJsonArray &tracks, const QString &format);
  ~RipFiles();
  QJsonArray entries() const { return prepared; }
  QJsonArray completed() const;
  QJsonObject destination() const;
private:
  QString folder;
  std::unique_ptr<SafeFile> directory;
  QJsonArray prepared;
};
using RipEvent = std::function<void(const QJsonObject &)>;
// A single bounded JSON request; no shell commands, network access or profile I/O.
void runCdRequest(CdBackend &, const QJsonObject &, const RipEvent &);
int cdWorkerMain(CdBackend &);
} // namespace gene
