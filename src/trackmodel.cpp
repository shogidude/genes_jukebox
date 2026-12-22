// SPDX-License-Identifier: Apache-2.0
#include "trackmodel.h"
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
  if (role == Qt::UserRole)
    return t.id;
  if (role == Qt::ToolTipRole)
    return t.path +
           (t.removed ? "\nRemoved from library; occurrence retained." : "");
  if (role == Qt::ForegroundRole && t.removed)
    return QColor(150, 100, 100);
  if (role == Qt::DecorationRole && i.column() == 0 && artView) {
    auto rows = db.sql("SELECT image FROM artwork WHERE track_id=?", {t.id});
    QPixmap p;
    if (!rows.isEmpty())
      p.loadFromData(rows[0][0].toByteArray());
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
  return {"application/x-gene-track-ids"};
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
  return m;
}
void TrackModel::setIds(const QVector<Id> &v) {
  beginResetModel();
  ids = v;
  cache.clear();
  endResetModel();
}
void TrackModel::invalidate(Id id) {
  cache.remove(id);
  for (int row = 0; row < ids.size(); ++row)
    if (ids[row] == id)
      emit dataChanged(index(row, 0), index(row, columnCount() - 1));
}
void TrackModel::sort(int column, Qt::SortOrder order) {
  if (column < 0 || column >= columns().size())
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
    expression = "gene_fold(" + expression + ")";
  auto rows =
      db.sql("SELECT t.id FROM json_each(?) j JOIN tracks t ON t.id=j.value "
             "ORDER BY " +
                 expression + (order == Qt::AscendingOrder ? " ASC" : " DESC") +
                 ",cast(j.key AS INTEGER)",
             {QString::fromUtf8(
                 QJsonDocument(idsJson(ids)).toJson(QJsonDocument::Compact))});
  QVector<Id> sorted;
  sorted.reserve(ids.size());
  for (const auto &row : rows)
    sorted << row[0].toLongLong();
  setIds(sorted);
  emit orderChanged();
}
} // namespace gene
