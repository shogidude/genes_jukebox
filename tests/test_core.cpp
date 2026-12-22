// SPDX-License-Identifier: Apache-2.0
#include "boundary.h"
#include "library.h"
#include "queue.h"
#include "rules.h"
#include "scanner.h"
#include "visualizer.h"
#include <QtTest>
using namespace gene;
class CoreTests : public QObject {
  Q_OBJECT
private slots:
  void setOperations() {
    QVector<Id> a = {1, 2, 2, 3}, b = {2, 4};
    QCOMPARE(setOperation("union", a, b), QVector<Id>({1, 2, 3, 4}));
    QCOMPARE(setOperation("intersection", a, b), QVector<Id>({2}));
    QCOMPARE(setOperation("difference", a, b), QVector<Id>({1, 3}));
    QCOMPARE(setOperation("merge", a, b).size(), 6);
  }
  void libraryTransactions() {
    QTemporaryDir dir;
    Library db(QFileInfo(dir.path()).canonicalFilePath());
    Track a;
    a.path = "/fictional/one.flac";
    a.title = "Café Blue";
    a.artist = "Example Artist";
    a.duration = 240;
    a.releaseKey = "album-a";
    auto ids = db.import({a}, false);
    QCOMPARE(ids.size(), 1);
    QCOMPARE(db.select(searchQuery("cafe")).size(), 1);
    Id p = db.createPlaylist("Repeated", {ids[0], ids[0]});
    QCOMPARE(db.resolve(p).size(), 2);
    db.deletePlaylists({p});
    QCOMPARE(db.playlists().size(), 0);
    db.undo();
    QCOMPARE(db.resolve(p).size(), 2);
    db.lockPlaylist(p, true);
    QVERIFY_THROWS_EXCEPTION(Error, db.deletePlaylists({p}));
    db.recordVisit("visit", ids[0], 1, 230, false, false);
    QCOMPARE(db.track(ids[0]).plays, 0);
    db.recordVisit("visit", ids[0], 120, 231, false, false);
    QCOMPARE(db.track(ids[0]).plays, 1);
    db.recordVisit("visit", ids[0], 1, 232, false, false);
    QCOMPARE(db.track(ids[0]).plays, 1);
    db.setSetting("historyPaused", true);
    db.recordVisit("paused", ids[0], 500, 200, false, false);
    QCOMPARE(db.history().size(), 1);
  }
  void safeImportAndNoDiscovery() {
    QTemporaryDir temporary;
    QString root = QFileInfo(temporary.path()).canonicalFilePath();
    QDir().mkpath(root + "/selected");
    QDir().mkpath(root + "/sibling");
    QString fixture =
        qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
        "/native.flac";
    QVERIFY(QFile::copy(fixture, root + "/selected/one.flac"));
    QVERIFY(QFile::copy(fixture, root + "/sibling/hidden.flac"));
    QVERIFY(QFile::link(root + "/sibling", root + "/selected/link"));
    std::atomic_bool cancel = false;
    QVector<ScanRoot> roots = {{root + "/selected", true,
                                SafeFile::inspect(root + "/selected", true)}};
    auto result = Scanner::scan(roots, {}, cancel);
    QCOMPARE(result.size(), 1);
    QCOMPARE(result[0].group, QString("New"));
    Library db(root + "/profile");
    QCOMPARE(db.select().size(), 0);
    auto ids = db.import({result[0].track});
    QCOMPARE(db.select().size(), 1);
    QCOMPARE(db.import({result[0].track}), ids);
    auto correction = db.track(ids[0]);
    correction.title = "My title";
    correction.rating = 5;
    correction.tags = "instrumental";
    db.update(correction);
    db.import({result[0].track});
    QCOMPARE(db.track(ids[0]).title, QString("My title"));
    QVERIFY(QFile::copy(fixture, root + "/selected/new.flac"));
    QCOMPARE(db.select().size(), 1);
    QCOMPARE(db.select(searchQuery("new")).size(), 0);
    auto all = db.createPlaylist(
        "All approved", {},
        {{"field", "duration"}, {"op", "greater"}, {"value", 0}});
    QCOMPARE(db.resolve(all), ids);
    Decoder knownPlayback(db.track(ids[0]).path, db.track(ids[0]).identity);
    std::array<float, 512> played{};
    QVERIFY(knownPlayback.read(played.data(), 256) > 0);
    db.checkpoint();
    {
      Library reopened(root + "/profile", false, true);
      QCOMPARE(reopened.select(), ids);
      QCOMPARE(reopened.resolve(all), ids);
    }
    auto p = db.createPlaylist("Locked occurrences", {ids[0], ids[0]});
    db.lockPlaylist(p, true);
    db.removeTracks(ids);
    QCOMPARE(db.select().size(), 0);
    QCOMPARE(db.resolve(p).size(), 2);
    db.undo();
    QVERIFY(QFile::rename(root + "/selected/one.flac",
                          root + "/selected/detached.flac"));
    QVERIFY_THROWS_EXCEPTION(
        Error, Decoder(db.track(ids[0]).path, db.track(ids[0]).identity));
    Decoder replacement(root + "/selected/detached.flac");
    db.relink(ids[0], replacement.metadata());
    QCOMPARE(db.track(ids[0]).rating, 5);
    QCOMPARE(db.resolve(p), QVector<Id>({ids[0], ids[0]}));
    auto known = db.track(ids[0]);
    QVERIFY(QFile::rename(known.path, root + "/selected/original.flac"));
    QVERIFY(QFile::link(root + "/sibling/hidden.flac", known.path));
    QVERIFY_THROWS_EXCEPTION(Error, Decoder(known.path, known.identity));
    QVERIFY_THROWS_EXCEPTION(Error, db.import({known}));
    QCOMPARE(db.select().size(), 1);
  }
  void smartRulesVersionsAndFinder() {
    QTemporaryDir temporary;
    Library db(QFileInfo(temporary.path()).canonicalFilePath());
    QVector<Track> tracks;
    for (int i = 0; i < 4; ++i) {
      Track t;
      t.path = "/invented/" + QString::number(i);
      t.title = "Song " + QString::number(i);
      t.artist = i < 2 ? "Artist A" : "Artist B";
      t.rating = 5;
      t.duration = 200;
      t.year = 1965;
      t.lastPlayed =
          i == 0 ? QDateTime::currentSecsSinceEpoch() - 91 * 86400 : 0;
      t.plays = i == 0 ? 1 : 0;
      tracks << t;
    }
    auto ids = db.import(tracks, false);
    auto a = db.createPlaylist("A", {ids[0], ids[1], ids[1], ids[2]});
    auto b = db.createPlaylist("B", {ids[1], ids[3]});
    QJsonObject forgotten{
        {"all",
         QJsonArray{
             QJsonObject{{"field", "rating"}, {"op", "atLeast"}, {"value", 4}},
             QJsonObject{{"any", QJsonArray{QJsonObject{{"field", "lastPlayed"},
                                                        {"op", "older"},
                                                        {"value", 90}},
                                            QJsonObject{{"field", "lastPlayed"},
                                                        {"op", "never"}}}}}}}};
    auto s = db.createPlaylist("Forgotten Favorites", {}, forgotten);
    QCOMPARE(db.resolve(s).size(), 4);
    db.lockPlaylist(s, true);
    db.recordVisit("new", ids[0], 120, 120, false, false);
    QCOMPARE(db.resolve(s).size(), 3);
    auto c = db.createPlaylist(
        "Membership", {},
        {{"field", "playlist"}, {"op", "contains"}, {"value", a}});
    QVERIFY_THROWS_EXCEPTION(Error, db.deletePlaylists({a}));
    auto smart = db.playlist(c);
    smart.rules = {{"field", "playlist"}, {"op", "contains"}, {"value", c}};
    QVERIFY_THROWS_EXCEPTION(Error, db.editPlaylist(smart));
    auto matches = findPlaylists(db, {ids[1]}, {}, 1);
    QVERIFY(!matches.isEmpty());
    auto match = std::find_if(matches.begin(), matches.end(),
                              [&](auto x) { return x.playlist == a; });
    QVERIFY(match != matches.end());
    QCOMPARE(match->positions, QVector<int>({1, 2}));
    auto both = findPlaylists(db, {}, {"Artist A", "Artist B"}, 2, {ids[3]});
    QVERIFY(std::any_of(both.begin(), both.end(),
                        [&](auto x) { return x.playlist == a; }));
    QVERIFY(std::none_of(both.begin(), both.end(),
                         [&](auto x) { return x.playlist == b; }));
    auto p = db.playlist(a);
    auto oldVersion = db.versions(a).first()["version"].toInt();
    p.tracks = {ids[3]};
    db.editPlaylist(p);
    auto copy = db.restoreVersion(a, oldVersion, true);
    QCOMPARE(db.resolve(copy), QVector<Id>({ids[0], ids[1], ids[1], ids[2]}));
    QCOMPARE(db.resolve(a), QVector<Id>({ids[3]}));
    db.deletePlaylists({b, c});
    db.undo();
    QCOMPARE(db.resolve(b), QVector<Id>({ids[1], ids[3]}));
    QCOMPARE(db.playlist(c).rules["value"].toInteger(), a);
    QCOMPARE(
        db.select(searchQuery("artist:\"Artist A\" year:1960-1969 -missing"))
            .size(),
        2);
  }
  void backupsCollectionsAndImports() {
    QTemporaryDir temporary;
    QString root = QFileInfo(temporary.path()).canonicalFilePath();
    Library db(root + "/profile");
    QVector<Track> in;
    for (int disc = 1; disc <= 2; ++disc)
      for (int n : {1, 3}) {
        Track t;
        t.path = QString("/approved/disc%1/%2.flac").arg(disc).arg(n);
        t.title = QString("Movement %1.%2").arg(disc).arg(n);
        t.album = "Fictional Suite";
        t.releaseKey = "suite";
        t.disc = disc;
        t.track = n;
        t.trackTotal = 3;
        t.rating = 4;
        in << t;
      }
    auto ids = db.import(in, false);
    db.saveCollection("A", {"suite"});
    db.saveCollection("B", {"suite"});
    db.saveCollection("A", {});
    QCOMPARE(db.collectionTracks("B"), ids);
    QVERIFY(db.checkAlbum("suite").contains("missing numbered entries 2"));
    auto playlist = db.createPlaylist("Suite", ids);
    db.recordVisit("v", ids[0], 300, 10, false, false);
    db.setSetting("theme", "Dark");
    db.saveSession("Paused", {{"position", 40}, {"entries", QJsonArray()}});
    QString backup = root + "/copy.gene-backup";
    db.backup(backup);
    QCOMPARE(db.inspectBackup(backup)["tracks"].toInt(), 4);
    Library restored(root + "/restored");
    restored.restore(backup);
    QCOMPARE(restored.resolve(playlist), ids);
    QCOMPARE(restored.track(ids[0]).rating, 4);
    QCOMPARE(restored.history().size(), 1);
    QCOMPARE(restored.setting("theme").toString(), QString("Dark"));
    QFile corrupt(root + "/corrupt.gene-backup");
    QVERIFY(corrupt.open(QIODevice::WriteOnly));
    corrupt.write("not a database");
    corrupt.close();
    QVERIFY_THROWS_EXCEPTION(Error, restored.restore(corrupt.fileName()));
    QCOMPARE(restored.select().size(), 4);
    QFile list(root + "/input.m3u8");
    QVERIFY(list.open(QIODevice::WriteOnly));
    list.write(("#EXTM3U\n" + in[0].path +
                "\n/unknown/never-read.mp3\nhttps://example.invalid/music\n")
                   .toUtf8());
    list.close();
    QStringList unmatched;
    QCOMPARE(db.importM3u(list.fileName(), unmatched), QVector<Id>({ids[0]}));
    QCOMPARE(unmatched.size(), 2);
    db.exportM3u(root + "/export.m3u8", ids);
    QVERIFY_THROWS_EXCEPTION(Error, db.exportM3u(root + "/export.m3u8", ids));
    QVERIFY_THROWS_EXCEPTION(Error, db.backup(in[0].path));
    QVERIFY_THROWS_EXCEPTION(
        Error, Library missing(root + "/missing-portable", false));
    QVERIFY(!QFileInfo::exists(root + "/missing-portable"));
    QVERIFY_THROWS_EXCEPTION(Error, Library other(root + "/profile"));
  }
  void diskBackupsAndMigration() {
    QTemporaryDir temporary;
    QString root = QFileInfo(temporary.path()).canonicalFilePath();
    QString profile = root + "/profile";
    // The normal suite stays small; release checks run this same production
    // path above SQLite's 2 GiB allocation boundary, using generated data only.
    int mib = qEnvironmentVariableIntValue("GENE_BACKUP_TEST_MIB");
    if (!mib)
      mib = 24;
    QVERIFY(mib >= 8 && mib <= 4096);
    int count = (mib + 7) / 8;
    qint64 imageBytes = qint64(count) * 8 * 1024 * 1024;
    Id playlist;
    QVector<Id> ids;
    {
      Library db(profile);
      db.transaction([&] {
        for (int i = 0; i < count; ++i) {
          // SQL avoids nested import transactions and allocates no giant blob
          // in the test process.
          db.sql("INSERT INTO tracks(path,data) VALUES(?,?)",
                 {QString("/fictional/large-library/%1.flac").arg(i),
                  QString("{\"title\":\"Generated\",\"rating\":4}")});
          auto id = db.sql("SELECT last_insert_rowid()")[0][0].toLongLong();
          ids << id;
          db.sql("INSERT INTO artwork(track_id,image) VALUES(?,zeroblob(?))",
                 {id, 8 * 1024 * 1024});
        }
      });
      playlist = db.createPlaylist("Preserved repeats", {ids[0], ids[0]});
      db.setSetting("theme", "Dark");
      db.sql("DROP TABLE cover_jobs");
      db.sql("DROP TABLE cover_overrides");
      db.sql("DROP TABLE cover_images");
      db.sql("PRAGMA user_version=1");
    }
    QVERIFY(QFileInfo(profile + "/library.sqlite").size() > imageBytes);
    Library db(profile, false);
    QCOMPARE(db.sql("PRAGMA user_version")[0][0].toInt(), 2);
    auto backups = QDir(profile).entryList({"pre-migration-*.gene-backup"});
    QCOMPARE(backups.size(), 1);
    QString before = profile + "/" + backups[0];
    QVERIFY(QFileInfo(before).size() > imageBytes);
    QCOMPARE(db.inspectBackup(before)["tracks"].toInt(), count);
    Library restored(root + "/restored");
    restored.restore(before);
    QCOMPARE(restored.sql("PRAGMA user_version")[0][0].toInt(), 2);
    QCOMPARE(restored.select().size(), count);
    QCOMPARE(restored.resolve(playlist), QVector<Id>({ids[0], ids[0]}));
    QCOMPARE(restored.track(ids[0]).rating, 4);
    QCOMPARE(restored.setting("theme").toString(), QString("Dark"));
    QCOMPARE(restored.sql("SELECT sum(length(image)) FROM artwork")[0][0]
                 .toLongLong(), imageBytes);
    QString manual = root + "/manual.gene-backup";
    db.backup(manual);
    QCOMPARE(db.inspectBackup(manual)["tracks"].toInt(), count);
    QFile snapshot(manual);
    QVERIFY(snapshot.open(QIODevice::ReadOnly));
    auto header = snapshot.read(100);
    QCOMPARE(header.mid(18, 2), QByteArray(2, '\1'));
    QVERIFY(!(snapshot.permissions() & (QFile::ReadGroup | QFile::ReadOther)));
    snapshot.close();
    QVERIFY_THROWS_EXCEPTION(Error, db.backup(manual));
    QVERIFY(QFile::link(manual, root + "/linked.gene-backup"));
    QVERIFY_THROWS_EXCEPTION(Error, db.backup(root + "/linked.gene-backup"));
    QVERIFY_THROWS_EXCEPTION(Error, db.inspectBackup(root + "/linked.gene-backup"));
    // A WAL-format import must not discover or open adjacent sidecars.
    header[18] = header[19] = 2;
    writeNewFile(root + "/wal.gene-backup", header);
    QVERIFY_THROWS_EXCEPTION(Error, restored.restore(root + "/wal.gene-backup"));
    QCOMPARE(restored.select().size(), count);
    QVERIFY(QDir(root).entryList({".gene-snapshot-*"},
                               QDir::Dirs | QDir::Hidden).isEmpty());
    QVERIFY(QDir(profile).entryList({".gene-snapshot-*"},
                                  QDir::Dirs | QDir::Hidden).isEmpty());
  }
  void duplicateVariantsAndDateBoundary() {
    QTemporaryDir temporary;
    QString root = QFileInfo(temporary.path()).canonicalFilePath();
    QString fixtures =
        qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR);
    Library db(root + "/profile");
    QVector<Track> tracks;
    for (int i = 0; i < 4; ++i) {
      QString path = root + QString("/%1.wav").arg(i);
      QVERIFY(
          QFile::copy(fixtures + (i < 2 ? "/quiet.wav" : "/loud.wav"), path));
      Decoder decoder(path);
      auto track = decoder.metadata();
      track.title = "Shared title";
      track.artist = "Fictional performer";
      track.edition = i == 2 ? "Remaster" : i == 3 ? "Live" : "Original";
      tracks << track;
    }
    auto ids = db.import(tracks);
    QVERIFY(SafeFile::equalFiles(tracks[0].path, tracks[0].identity,
                                 tracks[1].path, tracks[1].identity));
    QVERIFY(!SafeFile::equalFiles(tracks[0].path, tracks[0].identity,
                                  tracks[2].path, tracks[2].identity));
    auto pairs = db.duplicates();
    QVERIFY(!pairs.isEmpty());
    for (auto pair : pairs)
      db.dismissDuplicate(pair.first, pair.second);
    QVERIFY(db.duplicates().isEmpty());
    QCOMPARE(db.select().size(), 4);
    auto rule = ruleQuery(
        {{"field", "lastPlayed"}, {"op", "older"}, {"value", 90}}, db);
    auto boundary = rule.parameters.last().toLongLong();
    for (int i = 0; i < 3; ++i) {
      auto track = db.track(ids[i]);
      track.lastPlayed = boundary + i - 1;
      db.update(track);
    }
    QCOMPARE(db.select(rule), QVector<Id>({ids[0]}));
    auto within = ruleQuery(
        {{"field", "lastPlayed"}, {"op", "within"}, {"value", 90}}, db);
    within.parameters = rule.parameters;
    QCOMPARE(db.select(within).size(), 2);
  }
  void shuffleSessionsAndPrivacy() {
    QTemporaryDir temporary;
    Library db(QFileInfo(temporary.path()).canonicalFilePath());
    QVector<Track> tracks;
    for (int i = 0; i < 8; ++i) {
      Track t;
      t.path = "/invented/" + QString::number(i);
      t.title = QString::number(i);
      t.artist = i % 2 ? "A" : "B";
      t.album = i < 4 ? "First" : "Second";
      t.releaseKey = t.album;
      t.track = i % 4 + 1;
      t.duration = 300;
      tracks << t;
    }
    auto ids = db.import(tracks, false);
    tracks = db.tracks(ids);
    for (auto mode : {Shuffle::Once, Shuffle::Persistent, Shuffle::Album,
                      Shuffle::Artist, Shuffle::Rediscovery}) {
      Queue q(123);
      q.replace(tracks + QVector<Track>{tracks[0]});
      q.setMode(mode);
      QSet<QString> seen;
      for (int n = q.advance(); n >= 0; n = q.advance()) {
        QVERIFY(!seen.contains(q.entries[n].occurrence));
        seen.insert(q.entries[n].occurrence);
        if (seen.size() == 3) {
          auto saved = q.save(75);
          Queue restored(888);
          restored.restore(saved, db);
          QCOMPARE(restored.remaining, q.remaining);
          q = std::move(restored);
        }
      }
      QCOMPARE(seen.size(), 9);
    }
    Queue q(12);
    q.replace(tracks);
    q.setMode(Shuffle::Album);
    QString previous;
    int last = 0;
    for (int i = q.advance(); i >= 0; i = q.advance()) {
      auto t = q.entries[i].track;
      if (t.releaseKey == previous)
        QVERIFY(t.track >= last);
      previous = t.releaseKey;
      last = t.track;
    }
    q.replace(tracks);
    q.setMode(Shuffle::Artist);
    previous.clear();
    for (int i = q.advance(); i >= 0; i = q.advance()) {
      QVERIFY(previous != q.entries[i].track.artist);
      previous = q.entries[i].track.artist;
    }
    q.replace({tracks[0]});
    q.setMode(Shuffle::Random);
    QCOMPARE(q.advance(), 0);
    QCOMPARE(q.advance(), 0);
    Track once;
    once.path = "/private/transient-never-save.wav";
    q.replace({tracks[0], once, tracks[1]});
    q.start(1);
    auto saved = q.save(30);
    QVERIFY(!QJsonDocument(saved).toJson().contains("transient"));
    QCOMPARE(saved["entries"].toArray().size(), 2);
    QCOMPARE(saved["position"].toDouble(), 0.0);
    db.setSetting("automaticSession", saved);
    db.setSetting("historyPaused", true);
    db.recordVisit("hidden", ids[0], 300, 120, false, false);
    QCOMPARE(db.track(ids[0]).position, 0.0);
    QCOMPARE(db.track(ids[0]).plays, 0);
    SourceBoundary boundary;
    QVERIFY(!boundary.activationAvailable());
    QVERIFY(!boundary.enterExternal(false, true, true));
    QVERIFY(!boundary.enterExternal(true, false, true));
    QVERIFY(!boundary.enterExternal(true, true, false));
    QVERIFY(boundary.enterExternal(true, true, true));
    QVERIFY(!boundary.visualAllowed());
    boundary.leaveExternal();
    QVERIFY(boundary.visualAllowed());
  }
  void interruptedTransactionsAndExports() {
    QTemporaryDir temp;
    QString root = QFileInfo(temp.path()).canonicalFilePath(),
            profile = root + "/profile";
    {
      Library db(profile);
      Track t;
      t.path = "/fictional/preserved.wav";
      t.title = "Preserved";
      db.import({t}, false);
      db.checkpoint();
    }
    for (auto operation : {"import", "schema"}) {
      QProcess child;
      child.start(QCoreApplication::applicationDirPath() + "/gene-crash-writer",
                  {profile, operation});
      QVERIFY(child.waitForFinished(10000));
      QCOMPARE(child.exitCode(), 71);
      Library db(profile, false);
      QCOMPARE(db.select().size(), 1);
      QCOMPARE(db.sql("PRAGMA user_version")[0][0].toInt(), 2);
      QVERIFY(db.sql("SELECT name FROM sqlite_master WHERE "
                     "name='incomplete_upgrade'")
                  .isEmpty());
    }
    QString binary = root + "/disguised.m3u8";
    QFile f(binary);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QByteArray bytes("ID3\0music", 9);
    f.write(bytes);
    f.close();
    QVERIFY_THROWS_EXCEPTION(Error, writeNewFile(binary, "#EXTM3U\n", true));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), bytes);
    f.close();
    QVERIFY(QFile::link(root, root + "/linked"));
    QVERIFY_THROWS_EXCEPTION(
        Error, Library unsafe(root + "/linked/new-profile", true));
    QVERIFY(!QFileInfo::exists(root + "/new-profile"));
  }
  void ambientIndependent() {
    SceneConfig c;
    for (int i = 0; i < 3; ++i) {
      c.scene = i;
      QCOMPARE(renderScene({320, 200}, 2.5, c, 0, true),
               renderScene({320, 200}, 2.5, c, 1, true));
      QVERIFY(renderScene({320, 200}, 2.5, c, 0, false) !=
              renderScene({320, 200}, 2.5, c, 1, false));
    }
  }
};
QTEST_MAIN(CoreTests)
#include "test_core.moc"
