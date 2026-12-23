// SPDX-License-Identifier: Apache-2.0
#include "trackmodel.h"
#include <QPainter>
#include <QPixmap>
namespace gene {
TrackModel::TrackModel(Library &d, QObject *p)
    : QAbstractTableModel(p), db(d) {}
QStringList TrackModel::columns() {
  return {"Title",         "Time",    "Artist",     "Album",       "Track",
          "Genre",         "Year",    "Rating",     "Plays",       "Favorite",
          "Album artist",  "Disc",    "Date added", "Last played", "Format",
          "Path",          "Edition", "Bitrate",    "Sample rate", "Bit depth",
          "Personal tags", "Notes",   "Skips",      "Listened"};
}
int TrackModel::rowCount(const QModelIndex &p) const {
  return p.isValid() ? 0 : ids.size();
}
int TrackModel::columnCount(const QModelIndex &p) const {
  return p.isValid() ? 0 : columns().size();
}
Track TrackModel::at(int row) const {
  if (row < 0 || row >= ids.size())
    return {};
  if (queueRows)
    return entryRows[row];
  auto id = ids[row];
  if (auto t = cache.object(id))
    return *t;
  auto t = db.track(id);
  cache.insert(id, new Track(t));
  return t;
}
QVariant TrackModel::data(const QModelIndex &i, int role) const {
  if (!i.isValid() || i.row() >= ids.size())
    return {};
  auto t = at(i.row());
  bool current = playingKey.isEmpty() ? t.id > 0 && t.id == playingId
                                      : keys.value(i.row()) == playingKey;
  int queued = t.id > 0 ? queuedCounts.value(t.id) : 0;
  if (role == Qt::UserRole)
    return t.id;
  if (role == Qt::UserRole + 1)
    return keys.value(i.row());
  if (role == Qt::UserRole + 2)
    return current;
  if (role == Qt::UserRole + 3)
    return queued;
  if (role == Qt::FontRole && current) {
    QFont font;
    font.setBold(true);
    return font;
  }
  if (role == Qt::BackgroundRole && current)
    return QColor(90, 160, 220, 45);
  if (role == Qt::AccessibleDescriptionRole)
    return (current ? (playbackRunning ? "Playing. " : "Paused. ")
                    : QString()) +
           (queued ? QString("%1 occurrence(s) in Now Playing.").arg(queued)
                   : QString());
  if (role == Qt::ToolTipRole)
    return t.path +
           (queued ? QString("\n%1 occurrence(s) in Now Playing").arg(queued)
                   : QString()) +
           (t.removed ? "\nRemoved from library; occurrence retained." : "");
  if (role == Qt::ForegroundRole && t.removed)
    return QColor(150, 100, 100);
  if (role == Qt::DecorationRole && i.column() == 0 && (current || queued)) {
    QPixmap icon(32, 22);
    icon.fill(Qt::transparent);
    QPainter paint(&icon);
    paint.setPen(QColor(35, 125, 190));
    QFont font;
    font.setBold(true);
    font.setPixelSize(16);
    paint.setFont(font);
    paint.drawText(icon.rect(), Qt::AlignCenter,
                   current ? (playbackRunning ? "▶" : "Ⅱ")
                           : QString::number(queued));
    return icon;
  }
  if (role == Qt::DecorationRole && i.column() == 0 && artView) {
    QPixmap p;
    p.loadFromData(db.coverImage(t.id));
    return p;
  }
  if (role != Qt::DisplayRole)
    return {};
  switch (i.column()) {
  case 0:
    return (t.removed ? "Unavailable · " : "") + t.title;
  case 1:
    return timeText(t.duration);
  case 2:
    return t.artist;
  case 3:
    return t.album;
  case 4:
    return t.track ? QVariant(t.track) : QVariant();
  case 5:
    return t.genre;
  case 6:
    return t.year ? QVariant(t.year) : QVariant();
  case 7:
    return QString(t.rating, QChar(0x2605));
  case 8:
    return t.plays;
  case 9:
    return t.favorite ? "♥" : "";
  case 10:
    return t.albumArtist;
  case 11:
    return t.disc ? QVariant(t.disc) : QVariant();
  case 12:
    return QDateTime::fromSecsSinceEpoch(t.added).toString("yyyy-MM-dd");
  case 13:
    return t.lastPlayed ? QDateTime::fromSecsSinceEpoch(t.lastPlayed)
                              .toString("yyyy-MM-dd")
                        : QString();
  case 14:
    return t.codec;
  case 15:
    return t.path;
  case 16:
    return t.edition;
  case 17:
    return t.bitrate ? QString::number(t.bitrate / 1000) + " kb/s" : QString();
  case 18:
    return t.rate ? QString::number(t.rate) + " Hz" : QString();
  case 19:
    return t.bits ? QString::number(t.bits) : QString();
  case 20:
    return t.tags;
  case 21:
    return t.notes;
  case 22:
    return t.skips;
  case 23:
    return timeText(t.listened);
  }
  return {};
}
QVariant TrackModel::headerData(int s, Qt::Orientation o, int role) const {
  if (role == Qt::DisplayRole)
    return o == Qt::Horizontal ? QVariant(columns().value(s)) : QVariant(s + 1);
  return {};
}
Qt::ItemFlags TrackModel::flags(const QModelIndex &i) const {
  return QAbstractTableModel::flags(i) | Qt::ItemIsDragEnabled;
}
QStringList TrackModel::mimeTypes() const {
  return {"application/x-gene-track-ids",
          "application/x-gene-queue-occurrences"};
}
QMimeData *TrackModel::mimeData(const QModelIndexList &indexes) const {
  auto *m = new QMimeData;
  QSet<int> seen;
  QVector<int> rows;
  for (auto i : indexes)
    if (!seen.contains(i.row())) {
      rows << i.row();
      seen.insert(i.row());
    }
  std::sort(rows.begin(), rows.end());
  QVector<Id> selected;
  for (int r : rows)
    selected << ids[r];
  QJsonArray selectedRows;
  for (int row : rows)
    selectedRows << row;
  m->setData("application/x-gene-rows",
             QJsonDocument(selectedRows).toJson(QJsonDocument::Compact));
  m->setData("application/x-gene-track-ids",
             QJsonDocument(idsJson(selected)).toJson(QJsonDocument::Compact));
  if (queueRows) {
    QJsonArray occurrences;
    for (int row : rows)
      occurrences << keys.value(row);
    m->setData("application/x-gene-queue-occurrences",
               QJsonDocument(occurrences).toJson(QJsonDocument::Compact));
  }
  return m;
}
void TrackModel::setIds(const QVector<Id> &v, const QStringList &rowKeys) {
  beginResetModel();
  ids = v;
  queueRows = false;
  entryRows.clear();
  keys = rowKeys;
  if (keys.size() != ids.size()) {
    keys.clear();
    keys.reserve(ids.size());
    QHash<Id, int> occurrences;
    occurrences.reserve(ids.size());
    if (libraryKeys.isEmpty())
      libraryKeys.reserve(ids.size());
    for (Id id : ids) {
      int ordinal = occurrences[id]++;
      if (ordinal == 0) {
        auto found = libraryKeys.constFind(id);
        if (found == libraryKeys.cend()) {
          auto key = QStringLiteral("track:") + QString::number(id) +
                     QStringLiteral(":0");
          libraryKeys.insert(id, key);
          keys << key;
        } else
          keys << found.value();
      } else
        keys << QStringLiteral("track:") + QString::number(id) + ':' +
                    QString::number(ordinal);
    }
  }
  cache.clear();
  endResetModel();
}
void TrackModel::setEntries(const QVector<QueueEntry> &entries) {
  beginResetModel();
  ids.clear();
  keys.clear();
  entryRows.clear();
  cache.clear();
  queueRows = true;
  for (const auto &entry : entries) {
    ids << entry.track.id;
    keys << entry.occurrence;
    entryRows << entry.track;
  }
  endResetModel();
}
void TrackModel::setPlayback(Id id, QString key, bool running,
                             const QHash<Id, int> &queued) {
  if (playingId == id && playingKey == key && playbackRunning == running &&
      queuedCounts == queued)
    return;
  playingId = id;
  playingKey = std::move(key);
  playbackRunning = running;
  queuedCounts = queued;
  if (!ids.isEmpty())
    emit dataChanged(index(0, 0), index(ids.size() - 1, columnCount() - 1));
}
void TrackModel::invalidate(Id id) {
  cache.remove(id);
  for (int row = 0; row < ids.size(); ++row)
    if (ids[row] == id)
      emit dataChanged(index(row, 0), index(row, columnCount() - 1));
}
void TrackModel::sort(int column, Qt::SortOrder order) {
  if (queueRows || column < 0 || column >= columns().size())
    return;
  static const QStringList fields = {
      "title", "duration",   "artist", "album",    "track",       "genre",
      "year",  "rating",     "plays",  "favorite", "albumArtist", "disc",
      "added", "lastPlayed", "codec",  "path",     "edition",     "bitrate",
      "rate",  "bits",       "tags",   "notes",    "skips",       "listened"};
  QString field = fields[column];
  QString expression =
      field == "path" ? "t.path" : "json_extract(t.data,'$." + field + "')";
  bool text = QSet<int>{0, 2, 3, 5, 10, 14, 15, 16, 20, 21}.contains(column);
  if (text)
    expression = "gene_sort(" + expression + ")";
  auto rows = db.sql(
      "SELECT t.id,j.key FROM json_each(?) j JOIN tracks t ON t.id=j.value "
      "ORDER BY " +
          expression + (order == Qt::AscendingOrder ? " ASC" : " DESC") +
          ",cast(j.key AS INTEGER)",
      {QString::fromUtf8(
          QJsonDocument(idsJson(ids)).toJson(QJsonDocument::Compact))});
  QVector<Id> sorted;
  QStringList sortedKeys;
  sorted.reserve(ids.size());
  for (const auto &row : rows) {
    sorted << row[0].toLongLong();
    sortedKeys << keys.value(row[1].toInt());
  }
  setIds(sorted, sortedKeys);
  emit orderChanged();
}
} // namespace gene
