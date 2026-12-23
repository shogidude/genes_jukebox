// SPDX-License-Identifier: Apache-2.0
#include "types.h"
#include <algorithm>
namespace gene {
QJsonObject Identity::json() const {
  return {{"device", QString::number(device)},
          {"inode", QString::number(inode)},
          {"size", QString::number(size)},
          {"modified", QString::number(modified)}};
}
Identity Identity::fromJson(const QJsonObject &j) {
  return {j["device"].toString().toULongLong(),
          j["inode"].toString().toULongLong(),
          j["size"].toString().toULongLong(),
          j["modified"].toString().toLongLong()};
}
QJsonObject Track::json(bool art) const {
  QJsonObject j;
  j["path"] = path;
  j["title"] = title;
  j["artist"] = artist;
  j["albumArtist"] = albumArtist;
  j["album"] = album;
  j["genre"] = genre;
  j["edition"] = edition;
  j["releaseKey"] = releaseKey;
  j["format"] = format;
  j["codec"] = codec;
  j["tags"] = tags;
  j["notes"] = notes;
  j["credits"] = credits;
  j["originalTitle"] = originalTitle;
  j["track"] = track;
  j["trackTotal"] = trackTotal;
  j["disc"] = disc;
  j["discTotal"] = discTotal;
  j["year"] = year;
  j["originalYear"] = originalYear;
  j["rating"] = rating;
  j["plays"] = plays;
  j["skips"] = skips;
  j["rate"] = rate;
  j["bits"] = bits;
  j["channels"] = channels;
  j["bitrate"] = bitrate;
  j["favorite"] = favorite;
  j["removed"] = removed;
  j["duration"] = duration;
  j["listened"] = listened;
  j["position"] = position;
  j["id"] = id;
  j["added"] = added;
  j["lastPlayed"] = lastPlayed;
  j["identity"] = identity.json();
  for (auto pair : {std::pair{"loudness", loudness},
                    {"peak", peak},
                    {"trackGain", trackGain},
                    {"albumGain", albumGain}})
    if (pair.second)
      j[pair.first] = *pair.second;
  if (art)
    j["artwork"] = QString::fromLatin1(artwork.toBase64());
  return j;
}
Track Track::fromJson(const QJsonObject &j) {
  Track t;
  t.path = j["path"].toString();
  t.title = j["title"].toString();
  t.artist = j["artist"].toString();
  t.albumArtist = j["albumArtist"].toString();
  t.album = j["album"].toString();
  t.genre = j["genre"].toString();
  t.edition = j["edition"].toString();
  t.releaseKey = j["releaseKey"].toString();
  t.format = j["format"].toString();
  t.codec = j["codec"].toString();
  t.tags = j["tags"].toString();
  t.notes = j["notes"].toString();
  t.credits = j["credits"].toString();
  t.originalTitle = j["originalTitle"].toString();
  t.track = j["track"].toInt();
  t.trackTotal = j["trackTotal"].toInt();
  t.disc = j["disc"].toInt();
  t.discTotal = j["discTotal"].toInt();
  t.year = j["year"].toInt();
  t.originalYear = j["originalYear"].toInt();
  t.rating = j["rating"].toInt();
  t.plays = j["plays"].toInt();
  t.skips = j["skips"].toInt();
  t.rate = j["rate"].toInt();
  t.bits = j["bits"].toInt();
  t.channels = j["channels"].toInt();
  t.bitrate = j["bitrate"].toInt();
  t.id = j["id"].toInteger();
  t.added = j["added"].toInteger();
  t.lastPlayed = j["lastPlayed"].toInteger();
  t.favorite = j["favorite"].toBool();
  t.removed = j["removed"].toBool();
  t.duration = j["duration"].toDouble();
  t.listened = j["listened"].toDouble();
  t.position = j["position"].toDouble();
  t.identity = Identity::fromJson(j["identity"].toObject());
  t.artwork = QByteArray::fromBase64(j["artwork"].toString().toLatin1());
  if (j.contains("loudness"))
    t.loudness = j["loudness"].toDouble();
  if (j.contains("peak"))
    t.peak = j["peak"].toDouble();
  if (j.contains("trackGain"))
    t.trackGain = j["trackGain"].toDouble();
  if (j.contains("albumGain"))
    t.albumGain = j["albumGain"].toDouble();

  return t;
}
QString fold(QString s) {
  s = s.normalized(QString::NormalizationForm_D).toCaseFolded();
  QString out;
  out.reserve(s.size());
  for (QChar c : s)
    if (c.category() != QChar::Mark_NonSpacing)
      out += c;
  return out;
}
QString alphabeticalKey(QString s) {
  // Sorting only: search, display text and release/group identities retain articles.
  s = s.simplified();
  if (s.startsWith("the ", Qt::CaseInsensitive))
    s.remove(0, 4);
  else if (s.startsWith("a ", Qt::CaseInsensitive))
    s.remove(0, 2);
  return fold(s);
}
QStringList alphabeticallySorted(QStringList names) {
  std::stable_sort(names.begin(), names.end(), [](const auto &a, const auto &b) {
    return alphabeticalKey(a) < alphabeticalKey(b);
  });
  return names;
}
QString timeText(double s) {
  if (!std::isfinite(s) || s < 0)
    return {};
  auto n = qRound64(s);
  return n >= 3600
             ? QString("%1:%2:%3")
                   .arg(n / 3600)
                   .arg(n / 60 % 60, 2, 10, QChar('0'))
                   .arg(n % 60, 2, 10, QChar('0'))
             : QString("%1:%2").arg(n / 60).arg(n % 60, 2, 10, QChar('0'));
}
QString releaseIdentity(const Track &t) {
  QString folder = QFileInfo(t.path).absolutePath();
  if (t.disc > 0 &&
      QRegularExpression("^(disc|disk|cd)[ _-]*[0-9]+$",
                         QRegularExpression::CaseInsensitiveOption)
          .match(QFileInfo(folder).fileName())
          .hasMatch())
    folder = QFileInfo(folder).absolutePath();
  return fold(t.albumArtist.isEmpty() ? t.artist : t.albumArtist) + "\x1f" +
         fold(t.album) + "\x1f" + fold(t.edition) + "\x1f" +
         QString::number(t.year) + "\x1f" + folder;
}
QJsonArray idsJson(const QVector<Id> &v) {
  QJsonArray a;
  for (auto n : v)
    a.append(n);
  return a;
}
QVector<Id> jsonIds(const QJsonArray &a) {
  QVector<Id> v;
  for (auto n : a)
    v << n.toInteger();
  return v;
}
} // namespace gene
