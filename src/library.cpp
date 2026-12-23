// SPDX-License-Identifier: Apache-2.0
#include "library.h"
#include "rules.h"
#include "safe_file.h"
#include <cmath>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace gene {
static QByteArray json(const QJsonObject &o) {
  return QJsonDocument(o).toJson(QJsonDocument::Compact);
}
static QJsonObject object(const QVariant &v) {
  return QJsonDocument::fromJson(v.toByteArray()).object();
}
static void copyDatabase(sqlite3 *from, sqlite3 *to) {
  auto b = sqlite3_backup_init(to, "main", from, "main");
  if (!b)
    throw Error(QString::fromUtf8(sqlite3_errmsg(to)));
  int r;
  do {
    r = sqlite3_backup_step(b, 256);
  } while (r == SQLITE_OK);
  int f = sqlite3_backup_finish(b);
  if (r != SQLITE_DONE || f != SQLITE_OK)
    throw Error(QString("SQLite backup failed: %1. Original database retained.")
                    .arg(QString::fromUtf8(sqlite3_errmsg(to))));
}
Library::Library(const QString &p, bool create, bool ro)
    : profile(QDir::cleanPath(p)), readonly(ro) {
  if (!QDir::isAbsolutePath(profile))
    throw Error("Profile must be an absolute path.");
  if (!QDir(profile).exists()) {
    if (!create || readonly)
      throw Error("Profile is missing. Locate it explicitly; it has not been "
                  "replaced.");
    createPrivateDirectory(profile);
  }
  SafeFile verify(profile, {}, true);
  if (create && !QFileInfo::exists(profile + "/library.sqlite") &&
      !QDir(profile)
           .entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)
           .isEmpty())
    throw Error("A new profile needs an empty application folder, outside your "
                "music collection.");
  if (!readonly) {
    lock = std::make_unique<QLockFile>(profile + "/profile.lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock())
      throw Error("This profile is open in another instance. Close it or "
                  "choose another profile.");
  }
  QString file = profile + "/library.sqlite";
  if (QFileInfo(file).isSymLink())
    throw Error("Profile database must not be a symbolic link.");
  int flags = readonly
                  ? SQLITE_OPEN_READONLY
                  : SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
  if (sqlite3_open_v2(QFile::encodeName(file).constData(), &db,
                      flags | SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_NOFOLLOW,
                      nullptr) != SQLITE_OK) {
    QString error = QString::fromUtf8(sqlite3_errmsg(db));
    sqlite3_close(db);
    db = nullptr;
    throw Error(error);
  }
  auto closeOnFailure = qScopeGuard([&] {
    sqlite3_close(db);
    db = nullptr;
  });
  sqlite3_busy_timeout(db, 3000);
  sqlite3_limit(db, SQLITE_LIMIT_LENGTH, 16 * 1024 * 1024);
  sqlite3_limit(db, SQLITE_LIMIT_EXPR_DEPTH, 100);
  sqlite3_create_function_v2(
      db, "gene_fold", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS,
      nullptr,
      [](sqlite3_context *c, int, sqlite3_value **v) {
        auto s = fold(QString::fromUtf8(reinterpret_cast<const char *>(
                          sqlite3_value_text(v[0]))))
                     .toUtf8();
        sqlite3_result_text(c, s.constData(), s.size(), SQLITE_TRANSIENT);
      },
      nullptr, nullptr, nullptr);
  sqlite3_create_function_v2(
      db, "gene_sort", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS,
      nullptr,
      [](sqlite3_context *c, int, sqlite3_value **v) {
        auto s =
            alphabeticalKey(QString::fromUtf8(reinterpret_cast<const char *>(
                                sqlite3_value_text(v[0]))))
                .toUtf8();
        sqlite3_result_text(c, s.constData(), s.size(), SQLITE_TRANSIENT);
      },
      nullptr, nullptr, nullptr);
  sql("PRAGMA foreign_keys=ON");
  if (!readonly) {
    sql("PRAGMA journal_mode=WAL");
    sql("PRAGMA synchronous=FULL");
    migrate();
    sql("DELETE FROM cover_images WHERE key NOT IN (SELECT image_key FROM "
        "cover_overrides)");
  } else if (sql("PRAGMA user_version").value(0).value(0).toInt() < 1 ||
             sql("PRAGMA user_version").value(0).value(0).toInt() > 2)
    throw Error("Read-only profile has an unsupported schema.");
  closeOnFailure.dismiss();
}
Library::~Library() {
  if (db)
    sqlite3_close(db);
}
QVector<QVariantList> Library::sql(const QString &q,
                                   const QVariantList &args) const {
  sqlite3_stmt *s = nullptr;
  auto bytes = q.toUtf8();
  int r = sqlite3_prepare_v2(db, bytes.constData(), bytes.size(), &s, nullptr);
  if (r != SQLITE_OK)
    throw Error(QString::fromUtf8(sqlite3_errmsg(db)));
  std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> guard(
      s, sqlite3_finalize);
  for (int i = 0; i < args.size(); ++i) {
    auto v = args[i];
    if (v.isNull())
      r = sqlite3_bind_null(s, i + 1);
    else if (v.metaType().id() == QMetaType::QByteArray) {
      auto b = v.toByteArray();
      r = sqlite3_bind_blob(s, i + 1, b.constData(), b.size(),
                            SQLITE_TRANSIENT);
    } else if (v.metaType().id() == QMetaType::QString) {
      auto b = v.toString().toUtf8();
      r = sqlite3_bind_text(s, i + 1, b.constData(), b.size(),
                            SQLITE_TRANSIENT);
    } else if (v.metaType().id() == QMetaType::Double)
      r = sqlite3_bind_double(s, i + 1, v.toDouble());
    else
      r = sqlite3_bind_int64(s, i + 1, v.toLongLong());
    if (r != SQLITE_OK)
      throw Error("Could not bind database value.");
  }
  QVector<QVariantList> rows;
  while ((r = sqlite3_step(s)) == SQLITE_ROW) {
    QVariantList row;
    for (int i = 0; i < sqlite3_column_count(s); ++i) {
      switch (sqlite3_column_type(s, i)) {
      case SQLITE_INTEGER:
        row << QVariant::fromValue<qint64>(sqlite3_column_int64(s, i));
        break;
      case SQLITE_FLOAT:
        row << sqlite3_column_double(s, i);
        break;
      case SQLITE_TEXT:
        row << QString::fromUtf8(
            reinterpret_cast<const char *>(sqlite3_column_text(s, i)),
            sqlite3_column_bytes(s, i));
        break;
      case SQLITE_BLOB:
        row << QByteArray(static_cast<const char *>(sqlite3_column_blob(s, i)),
                          sqlite3_column_bytes(s, i));
        break;
      default:
        row << QVariant();
      }
    }
    rows << row;
  }
  if (r != SQLITE_DONE)
    throw Error(QString::fromUtf8(sqlite3_errmsg(db)));
  return rows;
}
void Library::transaction(const std::function<void()> &f) {
  if (readonly)
    throw Error("Profile is read-only.");
  sql("BEGIN IMMEDIATE");
  try {
    f();
    sql("COMMIT");
  } catch (...) {
    sql("ROLLBACK");
    throw;
  }
}
void Library::migrate() {
  int v = sql("PRAGMA user_version")[0][0].toInt();
  if (v > 2)
    throw Error("This profile was created by a newer application.");
  if (v == 2)
    return;
  if (sql("SELECT name FROM sqlite_master WHERE type='table'").size())
    backup(profile + "/pre-migration-" +
           QString::number(QDateTime::currentMSecsSinceEpoch()) +
           ".gene-backup");
  transaction([&] {
    if (v == 0) {
      sql("CREATE TABLE tracks(id INTEGER PRIMARY KEY,path TEXT UNIQUE NOT "
          "NULL,data TEXT NOT NULL CHECK(json_valid(data)),removed INTEGER "
          "GENERATED ALWAYS AS(coalesce(json_extract(data,'$.removed'),0)) "
          "STORED,duration REAL GENERATED ALWAYS "
          "AS(json_extract(data,'$.duration')) STORED,release_key TEXT "
          "GENERATED "
          "ALWAYS AS(json_extract(data,'$.releaseKey')) STORED)");
      sql("CREATE INDEX track_release ON tracks(release_key,removed)");
      sql("CREATE VIRTUAL TABLE track_fts USING "
          "fts5(title,artist,albumArtist,album,genre,edition,format,codec,path,"
          "tags,notes,credits,releaseKey,year,tokenize='unicode61 "
          "remove_diacritics 2',prefix='2 3 4')");
      sql("CREATE TABLE playlists(id INTEGER PRIMARY KEY,name TEXT NOT "
          "NULL,smart INTEGER NOT NULL,locked INTEGER NOT NULL DEFAULT 0,rules "
          "TEXT NOT NULL,edited INTEGER NOT NULL)");
      sql("CREATE TABLE occurrences(id INTEGER PRIMARY KEY,playlist_id INTEGER "
          "NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,track_id "
          "INTEGER "
          "NOT NULL REFERENCES tracks(id),position INTEGER NOT "
          "NULL,UNIQUE(playlist_id,position))");
      sql("CREATE INDEX occurrences_track ON occurrences(track_id)");
      sql("CREATE TABLE versions(id INTEGER PRIMARY KEY,playlist_id INTEGER "
          "NOT "
          "NULL,created INTEGER NOT NULL,data TEXT NOT NULL)");
      sql("CREATE TABLE settings(key TEXT PRIMARY KEY,value TEXT NOT NULL)");
      sql("CREATE TABLE sessions(name TEXT PRIMARY KEY,data TEXT NOT NULL)");
      sql("CREATE TABLE history(visit TEXT PRIMARY KEY,track_id INTEGER NOT "
          "NULL "
          "REFERENCES tracks(id),time INTEGER NOT NULL,listened REAL NOT "
          "NULL,position REAL NOT NULL,played INTEGER NOT NULL,skipped INTEGER "
          "NOT NULL)");
      sql("CREATE INDEX history_date ON history(time)");
      sql("CREATE TABLE collections(name TEXT PRIMARY KEY,releases TEXT NOT "
          "NULL)");
      sql("CREATE TABLE dismissed_duplicates(a INTEGER NOT NULL,b INTEGER NOT "
          "NULL,PRIMARY KEY(a,b))");
      sql("CREATE TABLE artwork(track_id INTEGER PRIMARY KEY REFERENCES "
          "tracks(id),image BLOB NOT NULL)");
    }
    sql("CREATE TABLE cover_images(key TEXT PRIMARY KEY,image BLOB NOT NULL)");
    sql("CREATE TABLE cover_overrides(track_id INTEGER PRIMARY KEY REFERENCES "
        "tracks(id),image_key TEXT NOT NULL REFERENCES "
        "cover_images(key),source TEXT NOT NULL)");
    sql("CREATE TABLE cover_jobs(id INTEGER PRIMARY KEY,data TEXT NOT NULL,"
        "state TEXT NOT NULL DEFAULT 'Pending',checked INTEGER NOT NULL "
        "DEFAULT 0,"
        "image BLOB,slot INTEGER NOT NULL DEFAULT 0)");
    sql("CREATE INDEX cover_jobs_pending ON cover_jobs(slot,state,id)");
    sql("PRAGMA user_version=2");
  });
}
QByteArray Library::coverImage(Id id) const {
  if (!readonly || sql("PRAGMA user_version")[0][0].toInt() >= 2) {
    auto rows = sql("SELECT i.image FROM cover_overrides o JOIN cover_images i "
                    "ON i.key=o.image_key WHERE o.track_id=?",
                    {id});
    if (!rows.isEmpty())
      return rows[0][0].toByteArray();
  }
  return sql("SELECT image FROM artwork WHERE track_id=?", {id})
      .value(0)
      .value(0)
      .toByteArray();
}
QJsonObject Library::coverSource(Id id) const {
  if (readonly && sql("PRAGMA user_version")[0][0].toInt() == 1)
    return {};
  auto rows = sql("SELECT source FROM cover_overrides WHERE track_id=?", {id});
  return rows.isEmpty()
             ? QJsonObject{}
             : QJsonDocument::fromJson(rows[0][0].toByteArray()).object();
}
bool Library::hasCover(Id id) const {
  if (readonly && sql("PRAGMA user_version")[0][0].toInt() == 1)
    return !sql("SELECT 1 FROM artwork WHERE track_id=?", {id}).isEmpty();
  return !sql("SELECT 1 FROM cover_overrides WHERE track_id=? UNION ALL "
              "SELECT 1 FROM artwork WHERE track_id=? LIMIT 1",
              {id, id})
              .isEmpty();
}
int Library::changeCovers(const QVector<CoverChange> &changes) {
  struct Previous {
    Id id;
    QVariantList row;
  };
  QVector<Previous> previous;
  QSet<Id> seen;
  transaction([&] {
    for (const auto &change : changes) {
      if (change.image.size() > 8 * 1024 * 1024)
        throw Error("Cover image is too large.");
      QString key;
      if (!change.image.isEmpty()) {
        key = QString::fromLatin1(
            QCryptographicHash::hash(change.image, QCryptographicHash::Sha256)
                .toHex());
        sql("INSERT OR IGNORE INTO cover_images VALUES(?,?)",
            {key, change.image});
      }
      for (Id id : change.tracks) {
        if (seen.contains(id) || track(id).removed ||
            (change.onlyMissing && hasCover(id)))
          continue;
        seen.insert(id);
        auto old =
            sql("SELECT image_key,source FROM cover_overrides WHERE track_id=?",
                {id});
        if (key.isEmpty() && old.isEmpty())
          continue;
        previous << Previous{id, old.value(0)};
        sql("DELETE FROM cover_overrides WHERE track_id=?", {id});
        if (!key.isEmpty())
          sql("INSERT INTO cover_overrides VALUES(?,?,?)",
              {id, key,
               QString::fromUtf8(QJsonDocument(change.source)
                                     .toJson(QJsonDocument::Compact))});
      }
    }
  });
  if (!previous.isEmpty())
    pushUndo("Change album covers", [this, previous] {
      for (const auto &old : previous) {
        sql("DELETE FROM cover_overrides WHERE track_id=?", {old.id});
        if (!old.row.isEmpty())
          sql("INSERT INTO cover_overrides VALUES(?,?,?)",
              {old.id, old.row[0], old.row[1]});
      }
    });
  return previous.size();
}
Track Library::track(Id id) const {
  auto rows = sql("SELECT data FROM tracks WHERE id=?", {id});
  if (rows.isEmpty())
    throw Error("Track no longer exists: " + QString::number(id));
  auto t = Track::fromJson(object(rows[0][0]));
  t.id = id;
  return t;
}
std::optional<Track> Library::byPath(const QString &p) const {
  auto r = sql("SELECT id FROM tracks WHERE path=?", {QDir::cleanPath(p)});
  return r.isEmpty() ? std::nullopt
                     : std::optional(track(r[0][0].toLongLong()));
}
QVector<Id> Library::select(const Query &q, double *totalDuration) const {
  QString query = "SELECT id,duration FROM tracks WHERE " + q.where +
                  " ORDER BY " + q.order;
  if (q.limit > 0)
    query += " LIMIT " + QString::number(q.limit);
  QVector<Id> ids;
  double duration = 0;
  sqlite3_stmt *statement = nullptr;
  auto text = query.toUtf8();
  if (sqlite3_prepare_v2(db, text.constData(), text.size(), &statement,
                         nullptr) != SQLITE_OK)
    throw Error(QString::fromUtf8(sqlite3_errmsg(db)));
  std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> guard(
      statement, sqlite3_finalize);
  for (int i = 0; i < q.parameters.size(); ++i) {
    const auto &v = q.parameters[i];
    if (v.metaType().id() == QMetaType::QString) {
      auto bytes = v.toString().toUtf8();
      sqlite3_bind_text(statement, i + 1, bytes.constData(), bytes.size(),
                        SQLITE_TRANSIENT);
    } else if (v.metaType().id() == QMetaType::Double)
      sqlite3_bind_double(statement, i + 1, v.toDouble());
    else
      sqlite3_bind_int64(statement, i + 1, v.toLongLong());
  }
  int result = SQLITE_DONE;
  while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
    double d = sqlite3_column_double(statement, 1);
    if (q.durationLimit > 0 && duration + d > q.durationLimit)
      break;
    ids << sqlite3_column_int64(statement, 0);
    duration += d;
  }
  if (result != SQLITE_DONE && result != SQLITE_ROW)
    throw Error(QString::fromUtf8(sqlite3_errmsg(db)));
  if (totalDuration)
    *totalDuration = duration;
  return ids;
}
QVector<Track> Library::tracks(const QVector<Id> &ids) const {
  QVector<Track> v;
  for (auto id : ids)
    v << track(id);
  return v;
}
void Library::putTrack(const Track &t) {
  auto data = QString::fromUtf8(json(t.json()));
  sql("INSERT INTO tracks(id,path,data) VALUES(?,?,?) ON CONFLICT(id) DO "
      "UPDATE SET path=excluded.path,data=excluded.data",
      {t.id, t.path, data});
  sql("DELETE FROM track_fts WHERE rowid=?", {t.id});
  sql("INSERT INTO "
      "track_fts(rowid,title,artist,albumArtist,album,genre,edition,format,"
      "codec,path,tags,notes,credits,releaseKey,year) "
      "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
      {t.id, fold(t.title), fold(t.artist), fold(t.albumArtist), fold(t.album),
       fold(t.genre), fold(t.edition), t.format, t.codec, fold(t.path),
       fold(t.tags), fold(t.notes), fold(t.credits), fold(t.releaseKey),
       QString::number(t.year)});
  if (!t.artwork.isEmpty())
    sql("INSERT INTO artwork(track_id,image) VALUES(?,?) ON CONFLICT(track_id) "
        "DO UPDATE SET image=excluded.image",
        {t.id, t.artwork});
}
QVector<Id> Library::import(const QVector<Track> &in, bool revalidate) {
  QVector<Id> ids;
  transaction([&] {
    Id next =
        sql("SELECT coalesce(max(id),0)+1 FROM tracks")[0][0].toLongLong();
    for (auto t : in) {
      if (revalidate)
        SafeFile check(t.path, t.identity);
      auto old = byPath(t.path);
      if (old) {
        t.id = old->id;
        t.added = old->added;
        t.rating = old->rating;
        t.favorite = old->favorite;
        t.tags = old->tags;
        t.notes = old->notes;
        t.plays = old->plays;
        t.skips = old->skips;
        t.listened = old->listened;
        t.lastPlayed = old->lastPlayed;
        t.position = old->position;
        if (old->title != old->originalTitle)
          t.title = old->title;
        if (old->releaseKey != releaseIdentity(*old))
          t.releaseKey = old->releaseKey;
      } else {
        t.id = next++;
        t.added = QDateTime::currentSecsSinceEpoch();
      }
      t.removed = false;
      putTrack(t);
      ids << t.id;
    }
  });
  return ids;
}
void Library::pushUndo(QString s, std::function<void()> f) {
  undos << Undo{s, std::move(f)};
  if (undos.size() > 30)
    undos.removeFirst();
}
QString Library::undoLabel() const {
  return undos.isEmpty() ? QString() : undos.last().label;
}
void Library::undo() {
  if (undos.isEmpty())
    return;
  auto u = undos.last();
  transaction(u.apply);
  undos.removeLast();
}
void Library::update(Track t, bool u) {
  auto before = track(t.id);
  transaction([&] { putTrack(t); });
  if (u)
    pushUndo("Edit track", [this, before] { putTrack(before); });
}
void Library::removeTracks(const QVector<Id> &ids) {
  auto before = tracks(ids);
  transaction([&] {
    for (auto t : before) {
      t.removed = true;
      putTrack(t);
    }
  });
  pushUndo("Remove from library", [this, before] {
    for (auto t : before)
      putTrack(t);
  });
}
void Library::relink(Id id, const Track &replacement) {
  auto old = track(id), t = old;
  t.path = replacement.path;
  t.identity = replacement.identity;
  t.codec = replacement.codec;
  t.format = replacement.format;
  t.rate = replacement.rate;
  t.bits = replacement.bits;
  t.duration = replacement.duration;
  SafeFile check(t.path, t.identity);
  update(t);
}
Playlist Library::playlist(Id id) const {
  auto rows =
      sql("SELECT id,name,smart,locked,rules,edited FROM playlists WHERE id=?",
          {id});
  if (rows.isEmpty())
    throw Error("Referenced playlist does not exist: " + QString::number(id));
  auto r = rows[0];
  Playlist p{r[0].toLongLong(), r[1].toString(), r[2].toBool(),
             r[3].toBool(),     object(r[4]),    {},
             r[5].toLongLong()};
  for (auto e : sql("SELECT track_id FROM occurrences WHERE playlist_id=? "
                    "ORDER BY position",
                    {id}))
    p.tracks << e[0].toLongLong();
  return p;
}
QVector<Playlist> Library::playlists() const {
  QVector<Playlist> v;
  for (auto r : sql("SELECT id FROM playlists ORDER BY gene_sort(name),id"))
    v << playlist(r[0].toLongLong());
  return v;
}
QVector<Id> Library::resolve(Id id) const {
  auto p = playlist(id);
  return p.smart ? select(ruleQuery(p.rules, *this, id)) : p.tracks;
}
static QJsonObject playlistJson(const Playlist &p) {
  return {{"id", p.id},        {"name", p.name},
          {"smart", p.smart},  {"locked", p.locked},
          {"rules", p.rules},  {"tracks", idsJson(p.tracks)},
          {"edited", p.edited}};
}
static Playlist fromPlaylistJson(const QJsonObject &o) {
  return {o["id"].toInteger(),    o["name"].toString(),
          o["smart"].toBool(),    o["locked"].toBool(),
          o["rules"].toObject(),  jsonIds(o["tracks"].toArray()),
          o["edited"].toInteger()};
}
void Library::putPlaylist(const Playlist &p, bool revision) {
  sql("INSERT INTO playlists(id,name,smart,locked,rules,edited) "
      "VALUES(?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET "
      "name=excluded.name,smart=excluded.smart,locked=excluded.locked,rules="
      "excluded.rules,edited=excluded.edited",
      {p.id, p.name, p.smart, p.locked, QString::fromUtf8(json(p.rules)),
       p.edited});
  sql("DELETE FROM occurrences WHERE playlist_id=?", {p.id});
  for (int i = 0; i < p.tracks.size(); ++i)
    sql("INSERT INTO occurrences(playlist_id,track_id,position) VALUES(?,?,?)",
        {p.id, p.tracks[i], i});
  if (revision)
    sql("INSERT INTO versions(playlist_id,created,data) VALUES(?,?,?)",
        {p.id, QDateTime::currentSecsSinceEpoch(),
         QString::fromUtf8(json(playlistJson(p)))});
}
Id Library::createPlaylist(QString name, const QVector<Id> &ids,
                           const QJsonObject &rules) {
  name = name.trimmed();
  if (name.isEmpty())
    throw Error("Give the playlist a name.");
  Playlist p;
  p.id = sql("SELECT coalesce(max(id),0)+1 FROM playlists")[0][0].toLongLong();
  p.name = name;
  p.tracks = ids;
  p.rules = rules;
  p.smart = !rules.isEmpty();
  p.edited = QDateTime::currentSecsSinceEpoch();
  if (p.smart) {
    p.tracks.clear();
    validateRules(rules, *this, p.id);
  }
  for (auto id : ids)
    if (id <= 0)
      throw Error("One-time files cannot be saved to playlists.");
  transaction([&] { putPlaylist(p); });
  pushUndo("Create playlist", [this, id = p.id] {
    for (auto x : playlists())
      if (ruleReferences(x.rules).contains(id))
        throw Error(
            "Resolve dependent rules before undoing playlist creation.");
    sql("DELETE FROM playlists WHERE id=?", {id});
  });
  return p.id;
}
void Library::editPlaylist(const Playlist &p) {
  auto old = playlist(p.id);
  if (old.locked)
    throw Error("Unlock this playlist before editing.");
  if (p.name.trimmed().isEmpty())
    throw Error("Playlist name is required.");
  if (p.smart)
    validateRules(p.rules, *this, p.id);
  auto next = p;
  next.edited = QDateTime::currentSecsSinceEpoch();
  transaction([&] { putPlaylist(next); });
  pushUndo("Edit playlist", [this, old] {
    if (playlist(old.id).locked)
      throw Error("Unlock the playlist before undo.");
    putPlaylist(old);
  });
}
void Library::lockPlaylist(Id id, bool lockValue) {
  auto p = playlist(id);
  p.locked = lockValue;
  transaction([&] { putPlaylist(p); });
}
void Library::deletePlaylists(const QVector<Id> &ids) {
  QSet<Id> selected(ids.begin(), ids.end());
  QVector<Playlist> before;
  for (auto id : ids) {
    auto p = playlist(id);
    if (p.locked)
      throw Error("Locked playlist: " + p.name);
    before << p;
  }
  for (auto p : playlists())
    if (!selected.contains(p.id))
      for (auto ref : ruleReferences(p.rules))
        if (selected.contains(ref))
          throw Error("Resolve the membership rule in ‘" + p.name +
                      "’ before deleting.");
  transaction([&] {
    for (auto id : ids)
      sql("DELETE FROM playlists WHERE id=?", {id});
  });
  pushUndo("Delete playlists", [this, before] {
    for (auto p : before)
      putPlaylist(p);
  });
}
void Library::bulkMembership(const QVector<Id> &lists, const QVector<Id> &ids,
                             bool add, bool skip) {
  QVector<Playlist> before;
  for (auto id : lists) {
    auto p = playlist(id);
    if (p.locked || p.smart)
      throw Error("Select unlocked regular playlists.");
    before << p;
  }
  transaction([&] {
    for (auto p : before) {
      if (add) {
        for (auto id : ids)
          if (!skip || !p.tracks.contains(id))
            p.tracks << id;
      } else {
        QSet<Id> remove(ids.begin(), ids.end());
        p.tracks.erase(std::remove_if(p.tracks.begin(), p.tracks.end(),
                                      [&](Id n) { return remove.contains(n); }),
                       p.tracks.end());
      }
      p.edited = QDateTime::currentSecsSinceEpoch();
      putPlaylist(p);
    }
  });
  pushUndo("Edit several playlists", [this, before] {
    for (auto p : before) {
      if (playlist(p.id).locked)
        throw Error("Unlock affected playlists before undo.");
      putPlaylist(p);
    }
  });
}
QVector<QJsonObject> Library::versions(Id id) const {
  QVector<QJsonObject> out;
  for (auto r : sql("SELECT id,created,data FROM versions WHERE playlist_id=? "
                    "ORDER BY id DESC",
                    {id})) {
    auto o = object(r[2]);
    o["version"] = r[0].toLongLong();
    o["created"] = r[1].toLongLong();
    out << o;
  }
  return out;
}
Id Library::restoreVersion(Id id, int version, bool copy) {
  auto r = sql("SELECT data FROM versions WHERE id=? AND playlist_id=?",
               {version, id});
  if (r.isEmpty())
    throw Error("Version not found.");
  auto p = fromPlaylistJson(object(r[0][0]));
  if (copy)
    return createPlaylist(p.name + " (restored)", p.tracks, p.rules);
  p.locked = false;
  editPlaylist(p);
  return p.id;
}
// Large playback lists use bounded chunks in the existing settings table. The
// pointer and all chunks change in one savepoint, including inside a
// transaction.
QByteArray Library::readLargeJson(const QVariant &stored) const {
  auto bytes = stored.toByteArray();
  if (!bytes.startsWith('{'))
    return bytes;
  auto manifest = QJsonDocument::fromJson(bytes).object();
  if (!manifest.contains("_geneLargeValue"))
    return bytes;
  const int count = manifest["parts"].toInt();
  const qint64 length = manifest["bytes"].toInteger();
  if (count < 1 || count > 256 || length < 1 || length > 256 * 1024 * 1024)
    throw Error("Saved value exceeds the supported size.");
  QString prefix = "largeValue/" + manifest["_geneLargeValue"].toString() + "/";
  QByteArray result;
  result.reserve(length);
  for (int i = 0; i < count; ++i) {
    auto rows = sql("SELECT value FROM settings WHERE key=?",
                    {prefix + QString::number(i)});
    if (rows.size() != 1)
      throw Error("Saved playback data is incomplete.");
    auto part = rows[0][0].toByteArray();
    if (part.size() > 1024 * 1024 || result.size() + part.size() > length)
      throw Error("Saved playback data is damaged.");
    result += part;
  }
  if (result.size() != length)
    throw Error("Saved playback data is incomplete.");
  return result;
}
QByteArray Library::writeLargeJson(const QByteArray &bytes,
                                   const QVariant &previous) {
  if (bytes.size() > 256 * 1024 * 1024)
    throw Error("Playback session is too large to save.");
  auto old = QJsonDocument::fromJson(previous.toByteArray()).object();
  if (old.contains("_geneLargeValue")) {
    auto prefix = "largeValue/" + old["_geneLargeValue"].toString() + "/";
    sql("DELETE FROM settings WHERE substr(key,1,length(?))=?",
        {prefix, prefix});
  }
  if (bytes.size() <= 8 * 1024 * 1024)
    return bytes;
  auto token = QUuid::createUuid().toString(QUuid::WithoutBraces);
  int count = 0;
  for (qsizetype at = 0; at < bytes.size(); at += 1024 * 1024)
    sql("INSERT INTO settings(key,value) VALUES(?,?)",
        {"largeValue/" + token + "/" + QString::number(count++),
         bytes.mid(at, 1024 * 1024)});
  return QJsonDocument(QJsonObject{{"_geneLargeValue", token},
                                   {"parts", count},
                                   {"bytes", qint64(bytes.size())}})
      .toJson(QJsonDocument::Compact);
}
QJsonValue Library::setting(const QString &key,
                            const QJsonValue &fallback) const {
  auto r = sql("SELECT value FROM settings WHERE key=?", {key});
  if (r.isEmpty())
    return fallback;
  auto a = QJsonDocument::fromJson(readLargeJson(r[0][0])).array();
  return a.isEmpty() ? fallback : a.at(0);
}
void Library::setSetting(const QString &key, const QJsonValue &v) {
  if (readonly)
    return;
  sql("SAVEPOINT gene_setting");
  try {
    auto old = sql("SELECT value FROM settings WHERE key=?", {key});
    auto value = writeLargeJson(
        QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact),
        old.isEmpty() ? QVariant() : old[0][0]);
    sql("INSERT INTO settings(key,value) VALUES(?,?) ON CONFLICT(key) DO "
        "UPDATE SET value=excluded.value",
        {key, value});
    sql("RELEASE gene_setting");
  } catch (...) {
    sql("ROLLBACK TO gene_setting");
    sql("RELEASE gene_setting");
    throw;
  }
}
void Library::saveSession(QString name, const QJsonObject &o) {
  if (name.trimmed().isEmpty())
    throw Error("Session name required.");
  sql("SAVEPOINT gene_session");
  try {
    auto old = sql("SELECT data FROM sessions WHERE name=?", {name});
    auto value =
        writeLargeJson(json(o), old.isEmpty() ? QVariant() : old[0][0]);
    sql("INSERT INTO sessions(name,data) VALUES(?,?) ON CONFLICT(name) DO "
        "UPDATE SET data=excluded.data",
        {name, value});
    sql("RELEASE gene_session");
  } catch (...) {
    sql("ROLLBACK TO gene_session");
    sql("RELEASE gene_session");
    throw;
  }
}
QMap<QString, QJsonObject> Library::sessions() const {
  QMap<QString, QJsonObject> m;
  for (auto r : sql("SELECT name,data FROM sessions ORDER BY name"))
    m[r[0].toString()] = QJsonDocument::fromJson(readLargeJson(r[1])).object();
  return m;
}
void Library::recordVisit(const QString &visit, Id id, double seconds,
                          double pos, bool skipped, bool completed, qint64 at) {
  if (id <= 0 || setting("historyPaused", false).toBool() || readonly)
    return;
  auto t = track(id);
  if (!std::isfinite(seconds) || seconds < 0)
    return;
  auto prior =
      sql("SELECT listened,played,skipped FROM history WHERE visit=?", {visit});
  double listened = seconds + (prior.isEmpty() ? 0 : prior[0][0].toDouble());
  bool played =
      (t.duration > 0 && listened >= std::min(t.duration / 2, 240.0)) ||
      (!prior.isEmpty() && prior[0][1].toBool());
  bool skip =
      (!played && skipped) || (!prior.isEmpty() && prior[0][2].toBool());
  if (!at)
    at = QDateTime::currentSecsSinceEpoch();
  transaction([&] {
    sql("INSERT INTO "
        "history(visit,track_id,time,listened,position,played,skipped) "
        "VALUES(?,?,?,?,?,?,?) ON CONFLICT(visit) DO UPDATE SET "
        "listened=excluded.listened,position=excluded.position,played=excluded."
        "played,skipped=excluded.skipped",
        {visit, id, at, listened, completed ? 0 : pos, played, skip});
    t.listened += seconds;
    t.position = completed ? 0 : pos;
    if (played && (prior.isEmpty() || !prior[0][1].toBool())) {
      ++t.plays;
      t.lastPlayed = at;
    }
    if (skip && (prior.isEmpty() || !prior[0][2].toBool()))
      ++t.skips;
    putTrack(t);
  });
}
void Library::recomputeHistory() {
  for (auto r : sql("SELECT id FROM tracks")) {
    auto t = track(r[0].toLongLong());
    auto stats = sql("SELECT "
                     "coalesce(sum(played),0),coalesce(sum(skipped),0),"
                     "coalesce(sum(listened),0),coalesce(max(CASE WHEN played "
                     "THEN time END),0) FROM history WHERE track_id=?",
                     {t.id})[0];
    t.plays = stats[0].toInt();
    t.skips = stats[1].toInt();
    t.listened = stats[2].toDouble();
    t.lastPlayed = stats[3].toLongLong();
    auto recent = sql("SELECT position FROM history WHERE track_id=? ORDER BY "
                      "time DESC LIMIT 1",
                      {t.id});
    t.position = recent.isEmpty() ? 0 : recent[0][0].toDouble();
    putTrack(t);
  }
}
void Library::clearHistory(qint64 start, qint64 end) {
  transaction([&] {
    sql("DELETE FROM history WHERE time BETWEEN ? AND ?", {start, end});
    recomputeHistory();
  });
}
QVector<QJsonObject> Library::history() const {
  QVector<QJsonObject> out;
  for (auto r :
       sql("SELECT visit,track_id,time,listened,position,played,skipped FROM "
           "history ORDER BY time DESC"))
    out << QJsonObject{
        {"visit", r[0].toString()},    {"track", r[1].toLongLong()},
        {"time", r[2].toLongLong()},   {"listened", r[3].toDouble()},
        {"position", r[4].toDouble()}, {"played", r[5].toBool()},
        {"skipped", r[6].toBool()}};
  return out;
}
void Library::checkpoint() {
  if (!readonly)
    sql("PRAGMA wal_checkpoint(TRUNCATE)");
}
namespace {
using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
// Both directions use private, disk-backed snapshots. Serializing an entire
// artwork-heavy library needs two database-sized allocations and fails above
// SQLite's single-allocation limit (just under 2 GiB).
class DiskSnapshot {
public:
  explicit DiskSnapshot(const QString &parent)
      : directory(snapshotTemplate(parent)), database(nullptr, sqlite3_close) {
    if (!directory.isValid())
      throw Error("Cannot create temporary backup storage. Check free disk "
                  "space and folder permissions.");
    SafeFile verify(directory.path(), {}, true);
  }
  QString file() const { return directory.path() + "/snapshot.sqlite"; }
  void open(bool readonly = false) {
    sqlite3 *handle = nullptr;
    int flags = readonly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE;
    int result = sqlite3_open_v2(
        QFile::encodeName(file()).constData(), &handle,
        flags | SQLITE_OPEN_FULLMUTEX | SQLITE_OPEN_NOFOLLOW, nullptr);
    database.reset(handle);
    if (result != SQLITE_OK)
      throw Error(QString("Cannot open backup storage: %1")
                      .arg(QString::fromUtf8(sqlite3_errmsg(handle))));
    sqlite3_limit(handle, SQLITE_LIMIT_LENGTH, 16 * 1024 * 1024);
    sqlite3_limit(handle, SQLITE_LIMIT_EXPR_DEPTH, 100);
    sqlite3_db_config(handle, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
    sqlite3_db_config(handle, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    configure("PRAGMA cache_size=-2048; PRAGMA mmap_size=0;");
    if (!readonly)
      configure("PRAGMA journal_mode=DELETE; PRAGMA synchronous=FULL;");
  }
  void configure(const char *sql) {
    if (sqlite3_exec(database.get(), sql, nullptr, nullptr, nullptr) !=
        SQLITE_OK)
      throw Error(QString("Cannot prepare backup storage: %1")
                      .arg(QString::fromUtf8(sqlite3_errmsg(database.get()))));
  }
  // Declared in this order so SQLite closes before temporary files are removed.
  QTemporaryDir directory;
  Database database;

private:
  static QString snapshotTemplate(const QString &parent) {
    SafeFile verify(parent, {}, true);
    return parent + "/.gene-snapshot-XXXXXX";
  }
};
void createSnapshotFile(QFile &out) {
  if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
      !out.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
    throw Error("Cannot create private backup storage.");
}
std::unique_ptr<DiskSnapshot> readSnapshot(const QString &file) {
  SafeFile safe(file);
  auto identity = safe.identity();
  if (identity.size < 100)
    throw Error("Backup is empty or incomplete.");
  auto snapshot = std::make_unique<DiskSnapshot>(
      QFileInfo(QDir::tempPath()).canonicalFilePath());
  QFile out(snapshot->file());
  createSnapshotFile(out);
  QByteArray buffer(65536, 0);
  quint64 offset = 0;
  while (offset < identity.size) {
    auto n =
        safe.read(buffer.data(),
                  std::min<quint64>(buffer.size(), identity.size - offset));
    if (n <= 0)
      throw Error("Cannot read the complete backup.");
    if (out.write(buffer.constData(), n) != n)
      throw Error(
          "Cannot copy backup for verification. Check free disk space.");
    offset += n;
  }
  if (safe.identity() != identity)
    throw Error("Backup changed while being verified.");
  if (!out.flush())
    throw Error(
        "Cannot finish backup verification copy. Check free disk space.");
  out.close();
  // Require a standalone rollback-format database before SQLite opens it, so
  // untrusted backups can never cause adjacent WAL/journal files to be read.
  SafeFile staged(snapshot->file());
  QByteArray header(100, 0);
  if (staged.read(header.data(), header.size()) != header.size() ||
      header.left(16) != QByteArray("SQLite format 3\0", 16) ||
      header[18] != 1 || header[19] != 1)
    throw Error("Invalid standalone backup.");
  snapshot->open(true);
  return snapshot;
}
QJsonObject validateSnapshot(sqlite3 *other) {
  auto scalar = [&](const char *q) {
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(other, q, -1, &statement, nullptr) != SQLITE_OK)
      throw Error("Invalid backup schema.");
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> guard(
        statement, sqlite3_finalize);
    if (sqlite3_step(statement) != SQLITE_ROW)
      throw Error("Invalid backup.");
    return QString::fromUtf8(
        reinterpret_cast<const char *>(sqlite3_column_text(statement, 0)));
  };
  if (scalar("PRAGMA quick_check") != "ok" ||
      (scalar("PRAGMA user_version") != "1" &&
       scalar("PRAGMA user_version") != "2"))
    throw Error("Corrupt or unsupported backup; current profile unchanged.");
  if (scalar("SELECT count(*) FROM pragma_foreign_key_check") != "0")
    throw Error("Backup contains broken references.");
  if (scalar("PRAGMA user_version") == "2") {
    if (scalar("SELECT count(*) FROM cover_jobs WHERE NOT json_valid(data)") !=
            "0" ||
        scalar("SELECT count(*) FROM cover_overrides WHERE NOT "
               "json_valid(source)") != "0")
      throw Error("Invalid cover metadata in backup.");
    scalar("SELECT count(*) FROM cover_images");
  }
  // All restored tables must be actual tables, never externally supplied views
  // or triggers.
  if (scalar("SELECT count(*) FROM sqlite_master WHERE type IN "
             "('trigger','view')") != "0")
    throw Error("Unexpected executable schema in backup.");
  return {{"tracks", scalar("SELECT count(*) FROM tracks").toInt()},
          {"playlists", scalar("SELECT count(*) FROM playlists").toInt()},
          {"history", scalar("SELECT count(*) FROM history").toInt()}};
}
} // namespace
void Library::backup(const QString &destination) const {
  if (QFileInfo(destination).suffix() != "gene-backup")
    throw Error("Use the .gene-backup extension.");
  for (auto root : setting("musicRoots").toArray())
    if (destination.startsWith(root.toString() + "/"))
      throw Error("Choose a backup destination outside music folders.");
  SafeFile parent(QFileInfo(destination).absolutePath(), {}, true);
  auto name = QFile::encodeName(QFileInfo(destination).fileName());
  struct stat existing{};
  if (::fstatat(parent.fd(), name.constData(), &existing,
                AT_SYMLINK_NOFOLLOW) == 0)
    throw Error("Choose a new backup file; existing files are never replaced.");
  DiskSnapshot snapshot(QFileInfo(destination).absolutePath());
  QFile out(snapshot.file());
  createSnapshotFile(out);
  out.close();
  snapshot.open();
  copyDatabase(db, snapshot.database.get());
  snapshot.configure("PRAGMA journal_mode=DELETE;");
  snapshot.database.reset();
  SafeFile completed(snapshot.file());
  if (::fsync(completed.fd()))
    throw Error("Cannot sync backup to disk; original database retained.");
  SafeFile temporary(snapshot.directory.path(), {}, true);
  // The temporary snapshot is on the destination filesystem. Publish it only
  // once complete, with no overwrite and no symlink-following window.
  if (::linkat(temporary.fd(), "snapshot.sqlite", parent.fd(), name.constData(),
               0))
    throw Error("Cannot publish backup. Choose a new file and check free disk "
                "space and folder permissions; original database retained.");
  if (::fsync(parent.fd()))
    throw Error("Backup was written, but its folder could not be synced.");
}
QJsonObject Library::inspectBackup(const QString &file) const {
  auto snapshot = readSnapshot(file);
  return validateSnapshot(snapshot->database.get());
}
void Library::restore(const QString &file) {
  if (readonly)
    throw Error("Profile is read-only.");
  auto snapshot = readSnapshot(file);
  validateSnapshot(snapshot->database.get());
  backup(profile + "/rollback-" +
         QString::number(QDateTime::currentMSecsSinceEpoch()) + ".gene-backup");
  copyDatabase(snapshot->database.get(), db);
  migrate();
  undos.clear();
}
QMap<QString, QStringList> Library::collections() const {
  QMap<QString, QStringList> m;
  for (auto r : sql("SELECT name,releases FROM collections ORDER BY name")) {
    QStringList a;
    for (auto v : QJsonDocument::fromJson(r[1].toByteArray()).array())
      a << v.toString();
    m[r[0].toString()] = a;
  }
  return m;
}
void Library::saveCollection(const QString &name, const QStringList &releases) {
  if (name.trimmed().isEmpty())
    throw Error("Collection name required.");
  auto old = collections();
  QJsonArray a;
  for (auto s : releases)
    a << s;
  sql("INSERT INTO collections(name,releases) VALUES(?,?) ON CONFLICT(name) DO "
      "UPDATE SET releases=excluded.releases",
      {name,
       QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact))});
  pushUndo("Edit collection", [this, name, old] {
    if (!old.contains(name))
      sql("DELETE FROM collections WHERE name=?", {name});
    else {
      QJsonArray a;
      for (auto s : old[name])
        a << s;
      sql("UPDATE collections SET releases=? WHERE name=?",
          {QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)),
           name});
    }
  });
}
void Library::deleteCollection(const QString &name) {
  auto old = collections().value(name);
  sql("DELETE FROM collections WHERE name=?", {name});
  pushUndo("Delete collection", [this, name, old] {
    QJsonArray a;
    for (auto s : old)
      a << s;
    sql("INSERT INTO collections VALUES(?,?)",
        {name,
         QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact))});
  });
}
QVector<Id> Library::collectionTracks(const QString &name) const {
  QVector<Id> v;
  for (auto key : collections().value(name)) {
    Query q;
    q.where += " AND release_key=?";
    q.parameters << key;
    q.order = "json_extract(data,'$.disc'),json_extract(data,'$.track'),id";
    v += select(q);
  }
  return v;
}
QString Library::checkAlbum(const QString &key) const {
  Query q;
  q.where += " AND release_key=?";
  q.parameters << key;
  QMap<int, QSet<int>> numbers;
  QMap<int, int> totals;
  for (auto t : tracks(select(q))) {
    numbers[t.disc].insert(t.track);
    totals[t.disc] = qMax(totals[t.disc], t.trackTotal);
  }
  QStringList lines;
  for (auto it = numbers.begin(); it != numbers.end(); ++it) {
    int max = totals[it.key()];
    if (!max) {
      lines << QString("Disc %1: declared total unknown")
                   .arg(it.key() ? it.key() : 1);
      for (int n : it.value())
        max = qMax(max, n);
    }
    QStringList missing;
    for (int i = 1; i <= max; ++i)
      if (!it.value().contains(i))
        missing << QString::number(i);
    if (!missing.isEmpty())
      lines << QString("Disc %1: missing numbered entries %2")
                   .arg(it.key() ? it.key() : 1)
                   .arg(missing.join(", "));
    else
      lines
          << QString("Disc %1: no evidenced gaps").arg(it.key() ? it.key() : 1);
  }
  return lines.join('\n');
}
QVector<QPair<Id, Id>> Library::duplicates() const {
  QVector<QPair<Id, Id>> out;
  for (auto r :
       sql("SELECT a.id,b.id FROM tracks a JOIN tracks b ON a.id<b.id AND "
           "gene_fold(json_extract(a.data,'$.title'))=gene_fold(json_extract(b."
           "data,'$.title')) AND "
           "gene_fold(json_extract(a.data,'$.artist'))=gene_fold(json_extract("
           "b.data,'$.artist')) WHERE a.removed=0 AND b.removed=0 AND NOT "
           "EXISTS(SELECT 1 FROM dismissed_duplicates d WHERE d.a=a.id AND "
           "d.b=b.id) LIMIT 1000"))
    out << qMakePair(r[0].toLongLong(), r[1].toLongLong());
  return out;
}
void Library::dismissDuplicate(Id a, Id b) {
  if (a > b)
    std::swap(a, b);
  sql("INSERT OR IGNORE INTO dismissed_duplicates VALUES(?,?)", {a, b});
}
QVector<Id> Library::importM3u(const QString &path,
                               QStringList &unmatched) const {
  SafeFile f(path);
  if (f.identity().size > 4 * 1024 * 1024)
    throw Error("Playlist is too large.");
  QByteArray bytes(int(f.identity().size), 0);
  auto n = f.read(bytes.data(), bytes.size());
  if (n < 0)
    throw Error("Cannot read playlist.");
  bytes.resize(n);
  QVector<Id> ids;
  for (auto line : QString::fromUtf8(bytes).split('\n')) {
    line = line.trimmed();
    if (line.isEmpty() || line.startsWith('#'))
      continue;
    if (line.contains("://") || line.startsWith("//")) {
      unmatched << line;
      continue;
    }
    QString p = QDir::cleanPath(
        QDir::isAbsolutePath(line)
            ? line
            : QFileInfo(path).absoluteDir().absoluteFilePath(line));
    auto t = byPath(p);
    if (t && !t->removed)
      ids << t->id;
    else
      unmatched << line;
  }
  return ids;
}
void Library::exportM3u(const QString &path, const QVector<Id> &ids,
                        bool overwrite) const {
  if (QFileInfo(path).suffix().toLower() != "m3u8")
    throw Error("Choose an M3U8 file.");
  if (byPath(path))
    throw Error("A music file cannot be an export destination.");
  QByteArray b = "#EXTM3U\n";
  for (auto id : ids) {
    if (id <= 0)
      continue;
    auto t = track(id);
    if (t.path.contains('\n') || t.path.contains('\r'))
      throw Error(
          "A path contains a newline and cannot be represented safely.");
    b += t.path.toUtf8() + "\n";
  }
  writeNewFile(path, b, overwrite);
}
} // namespace gene
