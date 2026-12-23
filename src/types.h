// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QtCore>
#include <optional>
#include <stdexcept>
namespace gene {
using Id = qint64;
struct Error : std::runtime_error {
  explicit Error(const QString &s) : std::runtime_error(s.toStdString()) {}
};
struct Identity {
  quint64 device = 0, inode = 0, size = 0;
  qint64 modified = 0;
  bool operator==(const Identity &) const = default;
  QJsonObject json() const;
  static Identity fromJson(const QJsonObject &);
};
struct Track {
  Id id = 0;
  QString path, title, artist, albumArtist, album, genre, edition, releaseKey,
      format, codec, tags, notes, credits;
  QString originalTitle;
  int track = 0, trackTotal = 0, disc = 0, discTotal = 0, year = 0,
      originalYear = 0, rating = 0, plays = 0, skips = 0, rate = 0, bits = 0,
      channels = 0, bitrate = 0;
  bool favorite = false, removed = false;
  double duration = 0, listened = 0, position = 0;
  qint64 added = 0, lastPlayed = 0;
  std::optional<double> loudness, peak, trackGain, albumGain;
  Identity identity;
  QByteArray artwork;
  QJsonObject json(bool includeArt = false) const;
  static Track fromJson(const QJsonObject &);
};
struct Playlist {
  Id id = 0;
  QString name;
  bool smart = false, locked = false;
  QJsonObject rules;
  QVector<Id> tracks;
  qint64 edited = 0;
};
struct ScanRoot {
  QString path;
  bool recursive = false;
  Identity identity;
};
struct ScanItem {
  Track track;
  QString group, error;
  bool selected = true;
};
QString fold(QString);
QString alphabeticalKey(QString);
QStringList alphabeticallySorted(QStringList);
QString timeText(double);
QString releaseIdentity(const Track &);
QJsonArray idsJson(const QVector<Id> &);
QVector<Id> jsonIds(const QJsonArray &);
} // namespace gene
Q_DECLARE_METATYPE(gene::Track)
Q_DECLARE_METATYPE(gene::ScanItem)
