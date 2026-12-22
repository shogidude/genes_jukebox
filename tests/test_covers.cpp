// SPDX-License-Identifier: Apache-2.0
#include "coverdialog.h"
#include "mainwindow.h"
#include <QtTest>
using namespace gene;
namespace {
QByteArray image(QColor color = Qt::blue, int size = 96) {
  QImage pixels(size, size, QImage::Format_RGB32);
  pixels.fill(color);
  QByteArray bytes;
  QBuffer out(&bytes);
  out.open(QIODevice::WriteOnly);
  pixels.save(&out, "PNG");
  return bytes;
}
Track track(QString folder, QString artist = "Fictional Artist",
            int number = 1) {
  Track t;
  t.path =
      "/fictional-private/" + folder + "/" + QString::number(number) + ".flac";
  t.album = "Evening Lanterns";
  t.artist = artist;
  t.albumArtist = artist;
  t.year = 2024;
  t.track = number;
  t.trackTotal = 2;
  t.releaseKey = releaseIdentity(t);
  return t;
}
QString releaseId(int n = 1) {
  return QString("00000000-0000-4000-8000-%1").arg(n, 12, 10, QChar('0'));
}
QJsonObject release(QString artist = "Fictional Artist", int n = 1) {
  return {{"id", releaseId(n)},
          {"title", "Evening Lanterns"},
          {"artist-credit", QJsonArray{QJsonObject{{"name", artist}}}},
          {"date", "2024-01-01"},
          {"track-count", 2}};
}
CoverResponse metadata(QJsonArray releases) {
  return {200, QJsonDocument(QJsonObject{{"releases", releases},
                                         {"count", releases.size()}})
                   .toJson()};
}
QPushButton *button(QObject &o, const char *name) {
  return o.findChild<QPushButton *>(name);
}
} // namespace
class CoverTests : public QObject {
  Q_OBJECT
private slots:
  void storageMigrationAndUndo() {
    QTemporaryDir root;
    QString profile = QFileInfo(root.path()).canonicalFilePath() + "/profile";
    QVector<Id> ids;
    auto embedded = image(Qt::green);
    {
      Library db(profile);
      auto a = track("a"), b = track("a", "Fictional Artist", 2);
      a.artwork = embedded;
      ids = db.import({a, b}, false);
      db.sql("DROP TABLE cover_jobs");
      db.sql("DROP TABLE cover_overrides");
      db.sql("DROP TABLE cover_images");
      db.sql("PRAGMA user_version=1");
      db.backup(QFileInfo(root.path()).canonicalFilePath() + "/v1.gene-backup");
    }
    {
      Library old(profile, false, true);
      QCOMPARE(old.coverImage(ids[0]), embedded);
    }
    {
      Library db(profile, false);
      QCOMPARE(db.sql("PRAGMA user_version")[0][0].toInt(), 2);
      QVERIFY(
          !QDir(profile).entryList({"pre-migration-*.gene-backup"}).isEmpty());
      auto albums = coverAlbums(db, {ids[1]}, true);
      QCOMPARE(albums.size(), 1);
      QCOMPARE(jsonIds(albums[0]["tracks"].toArray()), ids);
      auto cover = prepareCover(image());
      QCOMPARE(
          db.changeCovers({{ids, cover, {{"provider", "Local image"}}, true}}),
          1);
      QCOMPARE(db.coverImage(ids[0]), embedded);
      QCOMPARE(db.coverImage(ids[1]), cover);
      db.undo();
      QVERIFY(!db.hasCover(ids[1]));
      QCOMPARE(
          db.changeCovers({{ids, cover, {{"provider", "Local image"}}, false}}),
          2);
      QCOMPARE(db.sql("SELECT count(*) FROM cover_images")[0][0].toInt(), 1);
      QCOMPARE(
          db.sql("SELECT image FROM artwork WHERE track_id=?", {ids[0]})[0][0]
              .toByteArray(),
          embedded);
      QCOMPARE(db.changeCovers({{ids, {}, {}, false}}), 2);
      QCOMPARE(db.coverImage(ids[0]), embedded);
      QVERIFY(!db.hasCover(ids[1]));
      db.undo();
      QCOMPARE(db.coverImage(ids[0]), cover);
      db.backup(QFileInfo(root.path()).canonicalFilePath() +
                "/covers.gene-backup");
    }
    {
      Library db(profile, false);
      QCOMPARE(db.coverImage(ids[0]), prepareCover(image()));
      Library restored(QFileInfo(root.path()).canonicalFilePath() +
                       "/restored");
      restored.restore(QFileInfo(root.path()).canonicalFilePath() +
                       "/covers.gene-backup");
      QCOMPARE(restored.coverImage(ids[1]), db.coverImage(ids[1]));
      restored.restore(QFileInfo(root.path()).canonicalFilePath() +
                       "/v1.gene-backup");
      QCOMPARE(restored.sql("PRAGMA user_version")[0][0].toInt(), 2);
      QCOMPARE(restored.coverImage(ids[0]), embedded);
      QVERIFY(!restored.hasCover(ids[1]));
    }
  }
  void conservativeMatchingAndImages() {
    QJsonObject album{{"album", "Evening Lanterns"},
                      {"artist", "Fictional Artist"},
                      {"year", 2024},
                      {"trackCount", 2}};
    auto result = coverCandidates(album, {{"releases", QJsonArray{release()}}});
    QVERIFY(result[0].toObject()["confident"].toBool());
    auto ambiguous = coverCandidates(
        album,
        {{"releases", QJsonArray{release(), release("Fictional Artist", 2)}}});
    QVERIFY(!ambiguous[0].toObject()["confident"].toBool());
    album["edition"] = "Deluxe";
    QVERIFY(!coverCandidates(album, {{"releases", QJsonArray{release()}}})[0]
                 .toObject()["confident"]
                 .toBool());
    album["edition"] = "";
    album["artist"] = "Other Artist";
    QVERIFY(!coverCandidates(album, {{"releases", QJsonArray{release()}}})[0]
                 .toObject()["confident"]
                 .toBool());
    QVERIFY_THROWS_EXCEPTION(Error, prepareCover("not an image"));
    QVERIFY_THROWS_EXCEPTION(Error,
                             prepareCover(QByteArray(9 * 1024 * 1024, 'x')));
    QVERIFY_THROWS_EXCEPTION(
        Error, prepareCover("<svg xmlns='http://www.w3.org/2000/svg'/>"));
    QImage normalized;
    QVERIFY(normalized.loadFromData(prepareCover(image(Qt::blue, 1600))));
    QCOMPARE(normalized.size(), QSize(1200, 1200));
    QVERIFY(normalized.loadFromData(prepareCover(image())));
    QCOMPARE(normalized.size(), QSize(96, 96));
    QTemporaryDir temp;
    QString local = QFileInfo(temp.path()).canonicalFilePath() + "/cover.png";
    QFile f(local);
    QVERIFY(f.open(QIODevice::WriteOnly));
    auto original = image();
    f.write(original);
    f.close();
    auto read = readLocalCover(local);
    QCOMPARE(read, original);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), original);
    f.close();
    QVERIFY(QFile::link(local, QFileInfo(temp.path()).canonicalFilePath() +
                                   "/link.png"));
    QVERIFY_THROWS_EXCEPTION(
        Error, readLocalCover(QFileInfo(temp.path()).canonicalFilePath() +
                              "/link.png"));
  }
  void reviewApplyAndOfflineResume() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto a = track("a"), b = track("a", "Fictional Artist", 2),
         c = track("b", "Other Artist"), d = track("b", "Other Artist", 2),
         e = track("covered");
    a.artwork = image(Qt::green);
    e.artwork = image(Qt::green);
    auto ids = db.import({a, b, c, d, e}, false);
    int calls = 0;
    QVector<qint64> times;
    QStringList urls;
    auto transport = [&](QUrl url, qsizetype, CoverHttp::Done done) {
      ++calls;
      times << QDateTime::currentMSecsSinceEpoch();
      urls << url.toString();
      if (url.host() == "musicbrainz.org") {
        bool other = url.query().contains("Other");
        auto response = metadata(other ? QJsonArray{release("Other Artist", 2),
                                                    release("Other Artist", 3)}
                                       : QJsonArray{release()});
        if (calls == 1)
          QTimer::singleShot(200, this, [done, response] { done(response); });
        else
          done(response);
      } else
        done({200, image()});
    };
    {
      CoverLookup service(db, nullptr, transport);
      service.replaceJobs(coverAlbums(db, ids, true), true);
      QCOMPARE(service.jobIds().size(), 2);
      QTest::qWait(100);
      QCOMPARE(calls, 0);
      service.start();
      QTRY_VERIFY_WITH_TIMEOUT(!service.running(), 12000);
      auto jobs = service.jobIds();
      QCOMPARE(service.job(jobs[0])["state"].toString(), QString("Ready"));
      QVERIFY(service.job(jobs[0])["checked"].toBool());
      QVERIFY(!service.job(jobs[1])["checked"].toBool());
      QCOMPARE(service.applyChecked(), 1);
      QCOMPARE(db.coverImage(ids[0]), a.artwork);
      QVERIFY(db.hasCover(ids[1]));
      QVERIFY(!db.hasCover(ids[2]));
      service.choose(jobs[1], 1);
      QTRY_VERIFY_WITH_TIMEOUT(!service.running(), 6000);
      QVERIFY(!service.job(jobs[1])["checked"].toBool());
      service.check(jobs[1], true);
    }
    int before = calls;
    {
      CoverLookup resumed(db, nullptr, transport);
      QTest::qWait(120);
      QCOMPARE(calls, before);
      auto jobs = resumed.jobIds();
      QVERIFY(resumed.job(jobs[1])["checked"].toBool());
      QCOMPARE(resumed.applyChecked(), 2);
      QVERIFY(db.hasCover(ids[2]));
      db.undo();
      QVERIFY(!db.hasCover(ids[2]));
    }
    QVERIFY(times[1] - times[0] >= 1250);
    for (int i = 1; i < times.size(); ++i)
      QVERIFY2(times[i] - times[i - 1] >= 1050,
               "Requests exceeded the service throttle");
    for (auto u : urls) {
      QVERIFY(!u.contains("fictional-private"));
      QVERIFY(!u.contains(".flac"));
      QVERIFY(!u.contains("tracks="));
    }
    QVERIFY(
        CoverHttp::allowed(QUrl("https://ia800000.us.archive.org/image.jpg")));
    for (auto u :
         {"http://musicbrainz.org/", "https://localhost/a",
          "https://musicbrainz.org.evil.test/a", "https://archive.org:4430/a",
          "https://user@archive.org/a", "file:///tmp/image.png"})
      QVERIFY(!CoverHttp::allowed(QUrl(u)));
  }
  void cancellationBackoffAndFailures() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto ids =
        db.import({track("a"), track("a", "Fictional Artist", 2)}, false);
    int calls = 0;
    CoverHttp::Done delayed;
    CoverLookup service(
        db, nullptr, [&](QUrl url, qsizetype, CoverHttp::Done done) {
          ++calls;
          if (calls == 1) {
            delayed = done;
            return;
          }
          done(url.host() == "musicbrainz.org" ? metadata({release()})
                                               : CoverResponse{200, image()});
        });
    service.replaceJobs(coverAlbums(db, ids, true), true);
    service.start();
    QTRY_VERIFY_WITH_TIMEOUT(bool(delayed), 4000);
    service.pause();
    auto job = service.jobIds()[0];
    QCOMPARE(service.job(job)["state"].toString(), QString("Pending"));
    delayed(metadata({release()}));
    QCOMPARE(service.job(job)["state"].toString(), QString("Pending"));
    QCOMPARE(calls, 1);
    service.start();
    QTRY_VERIFY_WITH_TIMEOUT(!service.running(), 8000);
    QCOMPARE(service.job(job)["state"].toString(), QString("Ready"));
    service.cancel();
    QVERIFY(service.job(job)["checked"].toBool());
    int retries = 0;
    QVector<qint64> times;
    bool done = false;
    CoverResponse result;
    CoverHttp retry(nullptr, [&](QUrl, qsizetype, CoverHttp::Done callback) {
      times << QDateTime::currentMSecsSinceEpoch();
      ++retries;
      callback(retries == 1 ? CoverResponse{503, {}, {}, 2100}
                            : CoverResponse{200, "ok"});
    });
    retry.get(QUrl("https://musicbrainz.org/ws/2/release/"), 1024,
              [&](CoverResponse r) {
                result = r;
                done = true;
              });
    QTRY_VERIFY_WITH_TIMEOUT(done, 7000);
    QCOMPARE(result.status, 200);
    QCOMPARE(retries, 2);
    QVERIFY(times[1] - times[0] >= 2050);
    done = false;
    int redirected = 0;
    CoverHttp unsafe(nullptr, [&](QUrl, qsizetype, CoverHttp::Done callback) {
      ++redirected;
      callback({307, {}, {}, 0, QUrl("https://127.0.0.1/private")});
    });
    unsafe.get(QUrl("https://coverartarchive.org/release/"), 1024,
               [&](CoverResponse r) {
                 result = r;
                 done = true;
               });
    QTRY_VERIFY_WITH_TIMEOUT(done, 4000);
    QCOMPARE(redirected, 1);
    QVERIFY(result.error.contains("Blocked"));
    int mode = 0;
    CoverLookup failures(
        db, nullptr,
        [&](QUrl url, qsizetype, CoverHttp::Done callback) {
          if (url.host() == "musicbrainz.org")
            callback(mode == 0 ? CoverResponse{200, "invalid-json"}
                               : metadata({release()}));
          else
            callback(mode == 1 ? CoverResponse{200, "not-image"}
                     : mode == 3
                         ? CoverResponse{200, image(), "Interrupted transfer."}
                         : CoverResponse{200, image()});
        },
        true);
    failures.replaceJobs(coverAlbums(db, ids, false), false);
    auto j = failures.jobIds()[0];
    failures.start();
    QTRY_VERIFY_WITH_TIMEOUT(!failures.running(), 4000);
    QCOMPARE(failures.job(j)["state"].toString(), QString("Error"));
    mode = 1;
    failures.retryUnmatched();
    QTRY_VERIFY_WITH_TIMEOUT(!failures.running(), 6000);
    QCOMPARE(failures.job(j)["state"].toString(), QString("Error"));
    mode = 3;
    failures.retryUnmatched();
    QTRY_VERIFY_WITH_TIMEOUT(!failures.running(), 6000);
    QCOMPARE(failures.job(j)["state"].toString(), QString("Error"));
    QVERIFY(!db.hasCover(ids[0]));
    mode = 2;
    failures.retryUnmatched();
    QTRY_VERIFY_WITH_TIMEOUT(!failures.running(), 6000);
    QCOMPARE(failures.job(j)["state"].toString(), QString("Ready"));
  }
  void albumBoundariesAndMissingMetadata() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto a = track("compilation/Disc 1", "First Artist"),
         b = track("compilation/Disc 2", "Second Artist");
    a.albumArtist.clear();
    b.albumArtist.clear();
    a.disc = 1;
    b.disc = 2;
    a.discTotal = b.discTotal = 2;
    auto c = track("unrelated", "Unrelated Artist"),
         d = track("compilation/Disc 1", "First Artist");
    d.albumArtist.clear();
    d.edition = "Deluxe";
    d.path = "/fictional-private/compilation/Disc 1/deluxe.flac";
    auto ids = db.import({a, b, c, d}, false);
    auto albums = coverAlbums(db, {ids[0]}, true);
    QCOMPARE(albums.size(), 1);
    QCOMPARE(jsonIds(albums[0]["tracks"].toArray()),
             QVector<Id>({ids[0], ids[1]}));
    QVERIFY(albums[0]["mixed"].toBool());
    QCOMPARE(albums[0]["trackCount"].toInt(), 4);
    QCOMPARE(coverAlbums(db, ids, true).size(), 3);
    b.removed = true;
    b.id = ids[1];
    db.update(b);
    albums = coverAlbums(db, {ids[0]}, true);
    QCOMPARE(albums[0]["trackCount"].toInt(), 0);
    int calls = 0;
    CoverLookup service(db, nullptr,
                        [&](QUrl, qsizetype, CoverHttp::Done) { ++calls; });
    auto unknown = albums[0];
    unknown["album"] = "";
    service.replaceJobs({unknown}, true);
    service.start();
    QTRY_VERIFY(!service.running());
    QCOMPARE(calls, 0);
    QCOMPARE(service.job(service.jobIds()[0])["state"].toString(),
             QString("Error"));
  }
  void missingFrontsAndResponseLimits() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto ids =
        db.import({track("a"), track("a", "Fictional Artist", 2)}, false);
    int images = 0;
    CoverLookup service(
        db, nullptr, [&](QUrl url, qsizetype, CoverHttp::Done done) {
          if (url.host() == "musicbrainz.org")
            done(metadata({release(), release("Fictional Artist", 2)}));
          else {
            ++images;
            done(images == 1 ? CoverResponse{404, {}}
                             : CoverResponse{200, image()});
          }
        });
    service.replaceJobs(coverAlbums(db, ids, true), true);
    service.start();
    QTRY_VERIFY_WITH_TIMEOUT(!service.running(), 7000);
    auto id = service.jobIds()[0];
    auto result = service.job(id);
    QCOMPARE(result["state"].toString(), QString("Ready"));
    QCOMPARE(result["choice"].toInt(), 1);
    QVERIFY(!result["checked"].toBool());
    QVERIFY(
        result["candidates"].toArray()[0].toObject()["unavailable"].toBool());
    bool complete = false;
    CoverResponse response;
    CoverHttp oversized(nullptr, [](QUrl, qsizetype, CoverHttp::Done done) {
      done({200, QByteArray(2048, 'x')});
    });
    oversized.get(QUrl("https://musicbrainz.org/ws/2/release/"), 1024,
                  [&](CoverResponse r) {
                    response = r;
                    complete = true;
                  });
    QTRY_VERIFY_WITH_TIMEOUT(complete, 3000);
    QVERIFY(response.error.contains("size limit"));
    complete = false;
    int attempts = 0;
    CoverHttp tls(nullptr, [&](QUrl, qsizetype, CoverHttp::Done done) {
      ++attempts;
      done({0, {}, "TLS verification failed; no cover was downloaded."});
    });
    tls.get(QUrl("https://coverartarchive.org/release/"), 1024,
            [&](CoverResponse r) {
              response = r;
              complete = true;
            });
    QTRY_VERIFY_WITH_TIMEOUT(complete, 3000);
    QCOMPARE(attempts, 1);
    QVERIFY(response.error.contains("TLS"));
  }
  void serviceOutagePausesBulkQueue() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto ids = db.import({track("a"), track("b", "Second Artist")}, false);
    int requests = 0;
    CoverLookup service(db, nullptr,
                        [&](QUrl, qsizetype, CoverHttp::Done done) {
                          ++requests;
                          done({429, {}, {}, 3600001});
                        });
    service.replaceJobs(coverAlbums(db, ids, true), true);
    service.start();
    QTRY_VERIFY_WITH_TIMEOUT(!service.running(), 4000);
    QCOMPARE(requests, 1);
    auto jobs = service.jobIds();
    QCOMPARE(service.job(jobs[0])["state"].toString(), QString("Error"));
    QCOMPARE(service.job(jobs[1])["state"].toString(), QString("Pending"));
    QTest::qWait(1250);
    QCOMPARE(requests, 1);
    QVERIFY(service.progress().contains("paused"));
  }
  void automaticQueuePersistence() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto ids =
        db.import({track("a"), track("a", "Fictional Artist", 2)}, false);
    int calls = 0;
    CoverHttp::Done late;
    Id saved;
    {
      CoverLookup service(
          db, nullptr,
          [&](QUrl, qsizetype, CoverHttp::Done done) {
            ++calls;
            late = done;
          },
          2);
      service.enqueueAutomatic(coverAlbums(db, {ids[0]}, true));
      QTRY_VERIFY_WITH_TIMEOUT(bool(late), 4000);
      saved = service.jobIds()[0];
      service.enqueueAutomatic(coverAlbums(db, {ids[1]}, true));
      QCOMPARE(service.jobIds(), QVector<Id>{saved});
      QCOMPARE(calls, 1);
    }
    late(metadata(
        {release()})); // Destroyed controller cannot apply a late result.
    QVERIFY(!db.hasCover(ids[0]));
    bool outage = true;
    CoverLookup reopened(
        db, nullptr,
        [&](QUrl url, qsizetype, CoverHttp::Done done) {
          ++calls;
          if (outage)
            done({503, {}, {}, 3600001});
          else
            done(url.host() == "musicbrainz.org" ? metadata({release()})
                                                 : CoverResponse{200, image()});
        },
        2);
    QTest::qWait(100);
    QCOMPARE(calls, 1);
    QCOMPARE(reopened.job(saved)["state"].toString(), QString("Pending"));
    reopened.start();
    QTRY_VERIFY_WITH_TIMEOUT(!reopened.running(), 4000);
    QCOMPARE(reopened.job(saved)["state"].toString(), QString("Error"));
    QVERIFY(reopened.progress().contains("MusicBrainz returned HTTP 503"));
    outage = false;
    reopened.retryUnmatched();
    QTRY_VERIFY_WITH_TIMEOUT(!reopened.running(), 6000);
    QCOMPARE(reopened.job(saved)["state"].toString(), QString("Applied"));
    QVERIFY(db.hasCover(ids[0]) && db.hasCover(ids[1]));
    db.undo();
    QVERIFY(!db.hasCover(ids[0]) && !db.hasCover(ids[1]));
  }
  void nativeDialogWorkflow() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath() + "/profile");
    auto a = track("a"), b = track("a", "Fictional Artist", 2);
    a.artwork = image(Qt::green);
    auto ids = db.import({a, b, track("b", "Other Artist")}, false);
    int calls = 0;
    auto transport = [&](QUrl url, qsizetype, CoverHttp::Done done) {
      ++calls;
      done(url.host() == "musicbrainz.org" ? metadata({release()})
                                           : CoverResponse{200, image()});
    };
    CoverDialog dialog(db, {ids[1]}, {ids[0], ids[1]}, true, nullptr,
                       transport);
    dialog.show();
    dialog.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    auto *scope = dialog.findChild<QComboBox *>("coverScope");
    QCOMPARE(scope->count(), 3);
    scope->setCurrentIndex(1);
    QTest::mouseClick(button(dialog, "prepareCovers"), Qt::LeftButton);
    QCOMPARE(dialog.lookup().jobIds().size(), 1);
    QCOMPARE(calls, 0);
    QTest::mouseClick(button(dialog, "startCovers"), Qt::LeftButton);
    QTRY_VERIFY_WITH_TIMEOUT(!dialog.lookup().running(), 7000);
    QVERIFY(button(dialog, "applyCovers")->isEnabled());
    QVERIFY(
        dialog.findChild<QLabel *>("coverDetails")->text().contains("96 × 96"));
    auto evidence =
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR);
    QDir().mkpath(evidence);
    QVERIFY(dialog.grab().save(evidence + "/cover-review.png"));
    dialog.resize(850, 650);
    QTest::qWait(100);
    QVERIFY(dialog.grab().save(evidence + "/cover-review-narrow.png"));
    QVERIFY(dialog.width() <= 850);
    QVERIFY(dialog.height() <= 650);
    auto originalFont = dialog.font();
    auto largeFont = originalFont;
    largeFont.setPointSizeF(originalFont.pointSizeF() * 1.5);
    dialog.setFont(largeFont);
    dialog.resize(1100, 850);
    QTest::qWait(100);
    QVERIFY(dialog.grab().save(evidence + "/cover-review-large-text.png"));
    QVERIFY(dialog.rect().contains(
        QRect(button(dialog, "closeCovers")->mapTo(&dialog, QPoint()),
              button(dialog, "closeCovers")->size())));
    dialog.setFont(originalFont);
    dialog.resize(850, 650);

    QTest::mouseClick(button(dialog, "applyCovers"), Qt::LeftButton);
    QVERIFY(db.hasCover(ids[1]));
    QCOMPARE(db.coverImage(ids[0]), a.artwork);
    dialog.accept();
    CoverDialog single(db, {ids[0]}, {}, false, nullptr, transport);
    single.show();
    single.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&single));
    QCOMPARE(calls, 2);
    auto original = image(Qt::red, 128);
    QString local =
        QFileInfo(temp.path()).canonicalFilePath() + "/replacement.png";
    QFile file(local);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(original);
    file.close();
    bool previousNative =
        QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    QTimer::singleShot(80, [&] {
      auto *picker =
          qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
      QVERIFY(picker);
      picker->setDirectory(QFileInfo(local).absolutePath());
      QTimer::singleShot(250, picker, [picker, local] {
        picker->selectFile(local);
        auto *name = picker->findChild<QLineEdit *>("fileNameEdit");
        QVERIFY(name);
        name->setText(local);
        QMetaObject::invokeMethod(picker, "accept", Qt::QueuedConnection);
      });
      QTimer::singleShot(3000, picker, [picker] {
        if (picker->isVisible()) {
          QTest::qFail("Image picker did not accept the fixture", __FILE__,
                       __LINE__);
          picker->reject();
        }
      });
    });
    QTest::mouseClick(button(single, "chooseLocalCover"), Qt::LeftButton);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, previousNative);
    QCOMPARE(calls, 2);
    QVERIFY(single.findChild<QLabel *>("coverDetails")
                ->text()
                .contains("128 × 128"));
    QTest::mouseClick(button(single, "applyCovers"), Qt::LeftButton);
    QCOMPARE(db.coverImage(ids[0]), db.coverImage(ids[1]));
    QVERIFY(db.coverImage(ids[0]) != a.artwork);
    QTest::mouseClick(button(single, "undoCoverChange"), Qt::LeftButton);
    QCOMPARE(db.coverImage(ids[0]), a.artwork);
    QTest::mouseClick(button(single, "restoreEmbeddedCover"), Qt::LeftButton);
    QVERIFY(!db.hasCover(ids[1]));
    QTest::mouseClick(button(single, "undoCoverChange"), Qt::LeftButton);
    QVERIFY(db.hasCover(ids[1]));
    single.accept();
    auto savedJobs = dialog.lookup().jobIds();
    CoverDialog reopened(db, ids, ids, true, nullptr, transport);
    QCOMPARE(reopened.lookup().jobIds(), savedJobs);
    QTest::qWait(100);
    QCOMPARE(calls, 2);
    TrackModel model(db);
    model.artView = true;
    model.setIds(ids);
    QVERIFY(!model.data(model.index(0, 0), Qt::DecorationRole)
                 .value<QPixmap>()
                 .isNull());
    MainWindow main(db, true);
    QVERIFY(main.findChild<QAction *>("Find Missing Covers…"));
    QVERIFY(main.findChild<QAction *>("Change Album Cover…"));
  }
};
QTEST_MAIN(CoverTests)
#include "test_covers.moc"
