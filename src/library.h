// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "types.h"
#include <functional>
#include <sqlite3.h>
namespace gene {
struct Query {
  QString where = "removed=0";
  QVariantList parameters;
  QString order = "id";
  int limit = 0;
  double durationLimit = 0;
};
struct CoverChange {
  QVector<Id> tracks;
  QByteArray image; // Empty removes the override, revealing embedded artwork.
  QJsonObject source;
  bool onlyMissing = false;
};
class Library {
public:
  explicit Library(const QString &profile, bool create = true,
                   bool readOnly = false);
  ~Library();
  Library(const Library &) = delete;
  QString profilePath() const { return profile; }
  bool readOnly() const { return readonly; }
  QVector<QVariantList> sql(const QString &,
                            const QVariantList &args = {}) const;
  void transaction(const std::function<void()> &);
  Track track(Id) const;
  std::optional<Track> byPath(const QString &) const;
  QVector<Id> select(const Query &q = {},
                     double *totalDuration = nullptr) const;
  QVector<Track> tracks(const QVector<Id> &) const;
  QVector<Id> import(const QVector<Track> &, bool revalidate = true);
  void update(Track, bool undoable = true);
  void removeTracks(const QVector<Id> &);
  void relink(Id, const Track &);
  QVector<Playlist> playlists() const;
  Playlist playlist(Id) const;
  QVector<Id> resolve(Id) const;
  Id createPlaylist(QString, const QVector<Id> &,
                    const QJsonObject &rules = {});
  void editPlaylist(const Playlist &);
  void lockPlaylist(Id, bool);
  void deletePlaylists(const QVector<Id> &);
  void bulkMembership(const QVector<Id> &lists, const QVector<Id> &tracks,
                      bool add, bool skipExisting);
  QVector<QJsonObject> versions(Id) const;
  Id restoreVersion(Id, int, bool asCopy);
  bool canUndo() const { return !undos.empty(); }
  QString undoLabel() const;
  void undo();
  QJsonValue setting(const QString &, const QJsonValue &fallback = {}) const;
  void setSetting(const QString &, const QJsonValue &);
  void saveSession(QString, const QJsonObject &);
  QMap<QString, QJsonObject> sessions() const;
  void recordVisit(const QString &visit, Id, double listened, double position,
                   bool skipped, bool completed, qint64 time = 0);
  void clearHistory(qint64 start = 0,
                    qint64 end = std::numeric_limits<qint64>::max());
  QVector<QJsonObject> history() const;
  void backup(const QString &destination) const;
  QJsonObject inspectBackup(const QString &) const;
  void restore(const QString &);
  QMap<QString, QStringList> collections() const;
  void saveCollection(const QString &, const QStringList &);
  void deleteCollection(const QString &);
  QVector<Id> collectionTracks(const QString &) const;
  QString checkAlbum(const QString &) const;
  QVector<QPair<Id, Id>> duplicates() const;
  void dismissDuplicate(Id, Id);
  QVector<Id> importM3u(const QString &, QStringList &unmatched) const;
  void exportM3u(const QString &, const QVector<Id> &,
                 bool overwrite = false) const;
  void checkpoint();
  QByteArray coverImage(Id) const;
  QJsonObject coverSource(Id) const;
  bool hasCover(Id) const;
  int changeCovers(const QVector<CoverChange> &);

private:
  sqlite3 *db = nullptr;
  QString profile;
  bool readonly = false;
  std::unique_ptr<QLockFile> lock;
  struct Undo {
    QString label;
    std::function<void()> apply;
  };
  QVector<Undo> undos;
  void putTrack(const Track &);
  void putPlaylist(const Playlist &, bool revision = true);
  void pushUndo(QString, std::function<void()>);
  void migrate();
  void recomputeHistory();
  QByteArray readLargeJson(const QVariant &) const;
  QByteArray writeLargeJson(const QByteArray &, const QVariant &previous);
};
} // namespace gene
