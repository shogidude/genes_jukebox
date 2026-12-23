// SPDX-License-Identifier: Apache-2.0
#include "coverdialog.h"
#include "mainwindow.h"
#include "visualizer.h"
#include <QtTest>
#include <algorithm>
#include <sys/resource.h>
using namespace gene;
class UiTests : public QObject {
  Q_OBJECT
  QTimer modalWatch;
  static void visit(MainWindow &window, const QString &view, Id playlist = 0) {
    QTreeWidget *sidebar = nullptr;
    for (auto tree : window.findChildren<QTreeWidget *>())
      if (tree->accessibleName() == "Library sidebar")
        sidebar = tree;
    QVERIFY(sidebar);
    for (QTreeWidgetItemIterator it(sidebar); *it; ++it) {
      auto item = *it;
      if (item->data(0, Qt::UserRole).toString() == view &&
          (view != "Playlist" ||
           item->data(0, Qt::UserRole + 1).toLongLong() == playlist)) {
        sidebar->setCurrentItem(item);
        sidebar->setFocus();
        QTest::keyClick(sidebar, Qt::Key_Return);
        QCoreApplication::processEvents();
        return;
      }
    }
    QFAIL("Navigation destination missing");
  }
  static QVector<Id> visible(MainWindow &w) {
    QVector<Id> ids;
    for (int row = 0; row < w.trackTable()->model()->rowCount(); ++row)
      ids << w.trackTable()
                 ->model()
                 ->index(row, 0)
                 .data(Qt::UserRole)
                 .toLongLong();
    return ids;
  }
  static void renderUntil(MainWindow &w, const std::function<bool()> &done,
                          int timeout = 10000) {
    std::array<float, 2048> samples;
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done() && elapsed.elapsed() < timeout) {
      if (w.engine().playing() && (w.engine().bufferedFrames() >= 1024 ||
                                   w.engine().decodingFinished()))
        w.engine().render(samples.data(), 1024);
      QTest::qWait(2);
    }
    QVERIFY2(done(), "Playback condition timed out");
    QTest::qWait(70);
  }
private slots:
  void initTestCase() {
    modalWatch.setInterval(1000);
    connect(&modalWatch, &QTimer::timeout, this, [this] {
      auto dialog =
          qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (dialog && !dialog->windowTitle().startsWith("About") &&
          (property("expectedModalText").toString().isEmpty() ||
           dialog->text() != property("expectedModalText").toString())) {
        QTest::qFail(qPrintable("Unexpected modal error: " + dialog->text()),
                     __FILE__, __LINE__);
        dialog->reject();
      }
    });
    modalWatch.start();
  }

  void alphabeticalSorting() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    const QStringList names{"The Zebra", "Bravo", "A Cedar",
                            "The Apple", "The",   "A"};
    const QStringList expected{"A",       "The Apple", "Bravo",
                               "A Cedar", "The",       "The Zebra"};
    QVector<Track> tracks;
    for (int i = 0; i < names.size(); ++i) {
      Track t;
      t.path = QString("/fictional/alphabetical/%1.flac").arg(i);
      t.title = t.album = t.artist = t.albumArtist = t.genre = names[i];
      t.duration = 10;
      t.track = 1;
      t.releaseKey = releaseIdentity(t);
      tracks << t;
    }
    auto ids = db.import(tracks, false);
    for (int i = 0; i < names.size(); ++i) {
      db.createPlaylist(names[i], {ids[i]});
      db.saveCollection(names[i], {tracks[i].releaseKey});
    }
    MainWindow window(db, true);
    window.show();
    auto *table = window.trackTable();
    auto *groups = window.findChild<QTreeWidget *>("browseGroups");
    auto *split = window.findChild<QCheckBox *>("splitAlbumsByArtist");
    QTreeWidget *sidebar = nullptr;
    for (auto *tree : window.findChildren<QTreeWidget *>())
      if (tree->accessibleName() == "Library sidebar")
        sidebar = tree;
    QVERIFY(sidebar);
    QVERIFY(groups);
    QVERIFY(split);
    auto visibleNames = [&] {
      QStringList result;
      for (int i = 0; i < table->model()->rowCount(); ++i)
        result << table->model()->index(i, 0).data().toString();
      return result;
    };
    auto groupNames = [&] {
      QStringList result;
      for (int i = 1; i < groups->topLevelItemCount(); ++i)
        result << groups->topLevelItem(i)->text(0);
      return result;
    };
    auto navigate = [&](const QString &name) {
      auto found = sidebar->findItems(name, Qt::MatchExactly);
      QCOMPARE(found.size(), 1);
      sidebar->scrollToItem(found[0]);
      QTest::mouseClick(sidebar->viewport(), Qt::LeftButton, Qt::NoModifier,
                        sidebar->visualItemRect(found[0]).center());
      QCoreApplication::processEvents();
    };
    for (const auto &section : {"Playlists", "Album Collections"}) {
      auto items = sidebar->findItems(section, Qt::MatchExactly);
      QCOMPARE(items.size(), 1);
      QStringList children;
      for (int i = 0; i < items[0]->childCount(); ++i)
        children << items[0]->child(i)->text(0);
      QCOMPARE(children, expected);
    }
    for (auto *list : window.findChildren<QListWidget *>())
      if (QStringList{"Artist filter", "Album filter", "Genre filter"}.contains(
              list->accessibleName())) {
        QStringList actual;
        for (int i = 1; i < list->count(); ++i)
          actual << list->item(i)->text();
        QCOMPARE(actual, expected);
      }
    auto *header = table->horizontalHeader();
    const QPoint titleHeader(header->sectionViewportPosition(0) + 25,
                             header->height() / 2);
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                      titleHeader);
    QCOMPARE(visibleNames(), expected);
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                      titleHeader);
    auto reversed = expected;
    std::reverse(reversed.begin(), reversed.end());
    QCOMPARE(visibleNames(), reversed);
    for (const auto &section : {"Artists", "Albums", "Album Collections"}) {
      navigate(section);
      QCOMPARE(groupNames(), expected);
      QCOMPARE(visibleNames(), expected);
    }
    navigate("Albums");
    split->setChecked(true);
    QStringList splitNames;
    for (const auto &name : expected)
      splitNames << name + " · " + name;
    QCOMPARE(groupNames(), splitNames);
    split->setChecked(false);
    // Equal sorting keys must not merge actual album/artist identities.
    auto bare = tracks[3];
    bare.path = "/fictional/alphabetical/bare.flac";
    bare.title = bare.album = bare.artist = bare.albumArtist = "Apple";
    bare.releaseKey = releaseIdentity(bare);
    auto bareId = db.import({bare}, false).first();
    window.refresh();
    QCOMPARE(groups->topLevelItemCount(), 8);
    auto original = groups->findItems("The Apple", Qt::MatchExactly);
    auto withoutArticle = groups->findItems("Apple", Qt::MatchExactly);
    QCOMPARE(original.size(), 1);
    QCOMPARE(withoutArticle.size(), 1);
    groups->setCurrentItem(original[0]);
    QCOMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, 0).data(Qt::UserRole).toLongLong(),
             ids[3]);
    withoutArticle = groups->findItems("Apple", Qt::MatchExactly);
    groups->setCurrentItem(withoutArticle[0]);
    QCOMPARE(table->model()->rowCount(), 1);
    QCOMPARE(table->model()->index(0, 0).data(Qt::UserRole).toLongLong(),
             bareId);
    // Artist credits still rank by frequency, using the same alphabetical tie
    // rule.
    auto extra = tracks[0];
    extra.path = "/fictional/alphabetical/compilation.flac";
    extra.album = "The Apple";
    extra.artist = "A Cedar";
    extra.albumArtist.clear();
    extra.releaseKey = releaseIdentity(extra);
    db.import({extra}, false);
    window.refresh();
    original = groups->findItems("The Apple", Qt::MatchExactly);
    QCOMPARE(original[0]->text(1), "The Apple, A Cedar");
    groups->setCurrentItem(groups->topLevelItem(0));
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/alphabetical-albums.png"));
    db.setSetting("startup", "Last local session");
    window.close();
    MainWindow reopened(db, true);
    QCOMPARE(
        reopened.findChild<QTreeWidget *>("browseGroups")->topLevelItemCount(),
        8);
    for (int i = 0; i < ids.size(); ++i) {
      QCOMPARE(db.track(ids[i]).album, names[i]);
      QCOMPARE(db.track(ids[i]).artist, names[i]);
      QCOMPARE(db.track(ids[i]).releaseKey, tracks[i].releaseKey);
    }
  }

  void windowAndKeyboard() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    MainWindow window(db, true);
    window.show();
    QTest::qWait(200);
    QVERIFY(window.isVisible());
    QCOMPARE(window.trackTable()->model()->rowCount(), 0);
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/empty-window.png"));
    QVector<Track> tracks;
    for (auto name : {"mp3-vbr.mp3", "vorbis.ogg", "opus.opus"}) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          name);
      auto t = decoder.metadata();
      t.title = QString(name).startsWith("mp3")      ? "Morning Light"
                : QString(name).startsWith("vorbis") ? "Silver River"
                                                     : "Evening Lanterns";
      tracks << t;
    }
    auto ids = db.import(tracks);
    window.refresh();
    QTest::qWait(200);
    QCOMPARE(window.trackTable()->model()->rowCount(), 3);
    window.trackTable()->selectRow(1);
    window.searchField()->setFocus();
    QTest::keyClicks(window.searchField(), "Morning");
    QTRY_COMPARE(window.trackTable()->model()->rowCount(), 1);
    window.searchField()->clear();
    QTRY_COMPARE(window.trackTable()->model()->rowCount(), 3);
    QCOMPARE(
        window.trackTable()->selectionModel()->selectedRows().first().row(), 1);
    auto action = window.findChild<QAction *>("New Playlist from Selection");
    QVERIFY(action);
    QTimer::singleShot(50, [] {
      auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      if (d) {
        d->setTextValue("Keyboard Collection");
        d->accept();
      }
    });
    action->trigger();
    QCOMPARE(db.playlists().size(), 1);
    QCOMPARE(db.playlists()[0].tracks, QVector<Id>({ids[1]}));
    auto favorite = window.findChild<QAction *>("Toggle Favorite");
    favorite->trigger();
    QVERIFY(db.track(ids[1]).favorite);
    window.trackTable()->selectRow(0);
    window.playSelection();
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
    QVERIFY(window.engine().playing());
    std::array<float, 2048> audio;
    window.engine().render(audio.data(), 1024);
    QTest::qWait(100);
    QVERIFY(window.engine().position() > 0);
    window.engine().pause();
    QTest::qWait(200);
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/populated-window.png"));
    db.setSetting("textSize", 20);
    db.setSetting("rowHeight", 42);
    window.close();
    MainWindow large(db, true);
    large.show();
    large.resize(850, 650);
    QTest::qWait(200);
    QVERIFY(large.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/large-text-window.png"));
    large.close();
  }
  void clickableBackgroundCover() {
    QTemporaryDir temporary;
    QString root = QFileInfo(temporary.path()).canonicalFilePath();
    Library db(root + "/profile");
    db.setSetting("normalization", 0);
    QImage pixels(96, 96, QImage::Format_RGB32);
    pixels.fill(Qt::blue);
    QByteArray remote;
    QBuffer buffer(&remote);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(pixels.save(&buffer, "PNG"));
    QVector<Track> tracks;
    for (int i = 0; i < 3; ++i) {
      auto path = root + QString("/%1.wav").arg(i);
      QVERIFY(QFile::copy(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
              "/quiet.wav",
          path));
      Decoder decoder(path);
      auto t = decoder.metadata();
      t.title = QString("Song %1").arg(i + 1);
      t.album = i < 2 ? "Clear Album" : "Ambiguous Album";
      t.artist = t.albumArtist = "Example Artist";
      t.year = 2024;
      t.disc = t.discTotal = 1;
      t.track = i < 2 ? i + 1 : 1;
      t.trackTotal = i < 2 ? 2 : 1;
      if (i == 1)
        t.artwork =
            remote; // Existing embedded cover must survive automatic lookup.
      tracks << t;
    }
    auto ids = db.import(tracks);
    CoverLookup bulk(db), replacement(db, nullptr, {}, 1);
    bulk.replaceJobs(coverAlbums(db, {ids[0]}, true), true);
    replacement.replaceJobs(coverAlbums(db, {ids[2]}, false), false);
    auto bulkJobs = bulk.jobIds(), replacementJobs = replacement.jobIds();
    auto response = [](QString title, int count, bool ambiguous) {
      QJsonArray releases;
      for (int i = 1; i <= (ambiguous ? 2 : 1); ++i)
        releases << QJsonObject{
            {"id",
             QString("00000000-0000-4000-8000-%1").arg(i, 12, 10, QChar('0'))},
            {"title", title},
            {"date", "2024-01-01"},
            {"track-count", count},
            {"artist-credit",
             QJsonArray{QJsonObject{{"name", "Example Artist"}}}}};
      return CoverResponse{
          200, QJsonDocument(QJsonObject{{"releases", releases},
                                         {"count", releases.size()}})
                   .toJson()};
    };
    int calls = 0;
    CoverHttp::Done held;
    QStringList urls;
    auto transport = [&](QUrl url, qsizetype, CoverHttp::Done done) {
      ++calls;
      urls << url.toString();
      if (calls == 1)
        held = done;
      else if (url.host() == "musicbrainz.org")
        done(response("Ambiguous Album", 1, true));
      else
        done({200, remote});
    };
    MainWindow window(db, true, transport);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    auto *cover = window.findChild<QToolButton *>("albumCoverButton");
    auto *menu = window.findChild<QMenu *>("albumCoverMenu");
    auto *automatic = window.findChild<QAction *>("autoDownloadCover");
    auto *activity = window.findChild<QToolButton *>("backgroundCoverActivity");
    QVERIFY(cover && menu && automatic && activity);
    auto choose = [&](const char *name) {
      QTest::mouseClick(cover, Qt::LeftButton);
      auto *action = menu->findChild<QAction *>(name);
      QVERIFY(action && action->isEnabled());
      QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier,
                        menu->actionGeometry(action).center());
    };
    window.trackTable()->selectRow(0);
    QCOMPARE(cover->property("trackId").toLongLong(), ids[0]);
    QCOMPARE(calls, 0);
    window.playSelection();
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4800, 5000);
    quint64 rendered = 0;
    double energy = 0;
    QTimer render;
    connect(&render, &QTimer::timeout, &window, [&] {
      std::array<float, 960> pcm;
      window.engine().render(pcm.data(), 480);
      rendered += 480;
      for (float sample : pcm)
        energy += double(sample) * sample;
    });
    render.start(10);
    choose("autoDownloadCover");
    QTRY_VERIFY_WITH_TIMEOUT(bool(held), 4000);
    QVERIFY(!QApplication::activeModalWidget());
    QVERIFY(window.engine().playing());
    window.trackTable()->selectRow(2);
    auto placeholder = cover->icon().pixmap(68, 68).toImage();
    choose("autoDownloadCover");
    window.trackTable()->selectRow(0);
    choose(
        "autoDownloadCover"); // No duplicate job or canceled in-flight search.
    QCOMPARE(
        db.sql("SELECT count(*) FROM cover_jobs WHERE slot=2")[0][0].toInt(),
        2);
    QCOMPARE(calls, 1);
    QTest::mouseClick(activity, Qt::LeftButton);
    auto *review = window.findChild<CoverDialog *>("backgroundCoverDialog");
    QVERIFY(review && review->isVisible() && !review->isModal());
    QVERIFY(!QApplication::activeModalWidget());
    QPushButton *playback = nullptr;
    for (auto button : window.findChildren<QPushButton *>())
      if (button->accessibleName() == "Play or pause")
        playback = button;
    QVERIFY(playback);
    QTest::mouseClick(playback, Qt::LeftButton);
    QVERIFY(!window.engine().playing());
    QTest::mouseClick(playback, Qt::LeftButton);
    QVERIFY(window.engine().playing());
    review->close(); // Closing review leaves the background request alive.
    window.trackTable()->selectRow(2);
    held(response("Clear Album", 2, false));
    QTRY_VERIFY_WITH_TIMEOUT(db.hasCover(ids[0]), 6000);
    QCOMPARE(db.coverImage(ids[1]), remote);
    QVERIFY(!db.coverSource(ids[0]).isEmpty());
    QCOMPARE(cover->property("trackId").toLongLong(), ids[2]);
    QCOMPARE(cover->icon().pixmap(68, 68).toImage(), placeholder);
    QTRY_COMPARE_WITH_TIMEOUT(
        db.sql("SELECT count(*) FROM cover_jobs WHERE slot=2 AND state='Ready'")
            [0][0]
                .toInt(),
        1, 7000);
    QVERIFY(!db.hasCover(ids[2]));
    QVERIFY(rendered > 4800 && energy > 0);
    QVERIFY(window.engine().playing());
    QCOMPARE(bulk.jobIds(), bulkJobs);
    QCOMPARE(replacement.jobIds(), replacementJobs);
    QTest::mouseClick(activity, Qt::LeftButton);
    review = window.findChild<CoverDialog *>("backgroundCoverDialog");
    QVERIFY(review && !review->isModal());
    auto evidence =
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR);
    QDir().mkpath(evidence);
    review->resize(850, 650);
    QTest::qWait(100);
    QVERIFY(review->height() <= 650);
    QVERIFY(review->grab().save(evidence + "/background-cover-review.png"));
    auto *rows = review->findChild<QTreeWidget *>("coverResults");
    for (int i = 0; i < rows->topLevelItemCount(); ++i) {
      auto row = rows->topLevelItem(i);
      if (row->text(0) == "Ambiguous Album") {
        rows->setCurrentItem(row);
        row->setCheckState(0, Qt::Checked);
      }
    }
    QTest::mouseClick(review->findChild<QPushButton *>("applyCovers"),
                      Qt::LeftButton);
    QVERIFY(db.hasCover(ids[2]));
    QVERIFY(cover->icon().pixmap(68, 68).toImage() != placeholder);
    review->close();
    window.findChild<QAction *>("Undo")->trigger();
    QVERIFY(!db.hasCover(ids[2]));
    QCOMPARE(cover->icon().pixmap(68, 68).toImage(), placeholder);
    choose("replaceDisplayedCover");
    auto *replace = window.findChild<CoverDialog *>("coverDialog");
    QVERIFY(replace && replace->isVisible() && !replace->isModal());
    QVERIFY(!QApplication::activeModalWidget());
    replace->close();
    window.resize(850, 650);
    QTest::qWait(100);
    QVERIFY(window.grab().save(evidence + "/clickable-cover-narrow.png"));
    QVERIFY(window.rect().contains(
        QRect(activity->mapTo(&window, QPoint()), activity->size())));
    render.stop();
    window.close();
    int completedCalls = calls;
    MainWindow reopened(db, true, transport);
    reopened.show();
    QTest::qWait(150);
    QCOMPARE(calls, completedCalls);
    QVERIFY(reopened.findChild<QToolButton *>("backgroundCoverActivity")
                ->isVisible());
    reopened.close();
    Library readonly(db.profilePath(), false, true);
    MainWindow reader(readonly, true, transport);
    reader.show();
    reader.trackTable()->selectRow(2);
    QTest::mouseClick(reader.findChild<QToolButton *>("albumCoverButton"),
                      Qt::LeftButton);
    QVERIFY(!reader.findChild<QAction *>("autoDownloadCover")->isEnabled());
    QVERIFY(!reader.findChild<QAction *>("replaceDisplayedCover")->isEnabled());
    reader.findChild<QMenu *>("albumCoverMenu")->hide();
    reader.close();
    Library once(root + "/one-time");
    MainWindow ephemeral(once, true, transport);
    ephemeral.show();
    ephemeral.openOnce(tracks[0].path);
    QTest::qWait(100);
    QTest::mouseClick(ephemeral.findChild<QToolButton *>("albumCoverButton"),
                      Qt::LeftButton);
    QVERIFY(!ephemeral.findChild<QAction *>("autoDownloadCover")->isEnabled());
    QCOMPARE(once.sql("SELECT count(*) FROM cover_jobs")[0][0].toInt(), 0);
    QCOMPARE(calls, completedCalls);
    ephemeral.findChild<QMenu *>("albumCoverMenu")->hide();
    ephemeral.close();
    auto fixture = qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                   "/quiet.wav";
    for (const auto &t : tracks)
      QVERIFY(SafeFile::equalFiles(t.path, t.identity, fixture,
                                   SafeFile::inspect(fixture)));
    for (const auto &url : urls) {
      QVERIFY(!url.contains(root));
      QVERIFY(!url.contains(".wav"));
    }
  }
  void backgroundCoverRestoreCancellation() {
    QTemporaryDir temp;
    auto root = QFileInfo(temp.path()).canonicalFilePath();
    auto backup = root + "/incoming.gene-backup";
    Track t;
    t.path = "/fictional/original.flac";
    t.album = "Original Album";
    t.artist = t.albumArtist = "Example Artist";
    Library db(root + "/profile");
    db.import({t}, false);
    {
      Library incoming(root + "/incoming");
      t.path = "/fictional/restored.flac";
      t.album = "Restored Album";
      auto ids = incoming.import({t}, false);
      CoverLookup queued(incoming, nullptr, {}, 2);
      queued.replaceJobs(coverAlbums(incoming, ids, true), true);
      Queue q;
      q.consuming = true;
      q.append(incoming.tracks(ids));
      incoming.setSetting("automaticSession",
                          QJsonObject{{"version", 2},
                                      {"nowPlaying", q.save(7)},
                                      {"direct", QJsonObject{}},
                                      {"active", "now"}});
      incoming.backup(backup);
    }
    int calls = 0;
    CoverHttp::Done late;
    MainWindow window(db, true, [&](QUrl, qsizetype, CoverHttp::Done done) {
      ++calls;
      late = done;
    });
    window.show();
    window.trackTable()->selectRow(0);
    QTest::mouseClick(window.findChild<QToolButton *>("albumCoverButton"),
                      Qt::LeftButton);
    window.findChild<QMenu *>("albumCoverMenu")->hide();
    window.findChild<QAction *>("autoDownloadCover")->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(bool(late), 4000);
    bool oldNative =
        QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    auto restoreNative = qScopeGuard([&] {
      QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, oldNative);
    });
    QTimer approve;
    bool chosen = false, confirmed = false;
    connect(&approve, &QTimer::timeout, &window, [&] {
      if (auto picker =
              qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
        if (!chosen) {
          chosen = true;
          picker->setDirectory(root);
          QTimer::singleShot(250, picker, [picker, backup] {
            picker->selectFile(backup);
            auto name = picker->findChild<QLineEdit *>("fileNameEdit");
            if (name)
              name->setText(backup);
            QMetaObject::invokeMethod(picker, "accept", Qt::QueuedConnection);
          });
        }
      } else if (auto confirm = qobject_cast<QMessageBox *>(
                     QApplication::activeModalWidget())) {
        if (confirm->text() == property("expectedModalText").toString()) {
          confirmed = true;
          QTest::mouseClick(confirm->button(QMessageBox::Yes), Qt::LeftButton);
        }
      }
    });
    approve.start(20);
    setProperty(
        "expectedModalText",
        "Restore 1 tracks, 0 playlists, and 0 history events? A "
        "rollback copy will be kept. No music folders will be scanned.");
    auto restoreExpected =
        qScopeGuard([&] { setProperty("expectedModalText", QVariant()); });
    window.findChild<QAction *>("Restore Backup…")->trigger();
    approve.stop();
    QVERIFY(chosen && confirmed);
    QCOMPARE(db.track(db.select()[0]).album, QString("Restored Album"));
    QVERIFY(window.findChild<QLabel *>("viewHeading")
                ->text()
                .startsWith("Now Playing"));
    QCOMPARE(window.trackTable()->model()->rowCount(), 1);
    QVERIFY(!window.engine().playing());
    QCOMPARE(window.engine().position(), 7.0);
    QVERIFY(!window.findChild<QPushButton *>("undoNowPlaying")->isEnabled());
    late({200, "{\"releases\":[],\"count\":0}"});
    QTest::qWait(100);
    QCOMPARE(calls, 1);
    QCOMPARE(
        db.sql("SELECT state FROM cover_jobs WHERE slot=2")[0][0].toString(),
        QString("Pending"));
    QVERIFY(window.findChild<QToolButton *>("backgroundCoverActivity")
                ->isVisible());
    window.close();
  }
  void sidebarNavigation() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (int i = 0; i < 5; ++i) {
      Track t;
      t.title = QStringList{"Second Song", "First Song", "Deluxe Song",
                            "Uncredited Song", "Other Song"}[i];
      t.artist = QStringList{"Zulu", "Zulu", "Alpha", "", "All"}[i];
      t.albumArtist = t.artist;
      t.album = i < 3 ? "Shared Title" : "Quiet Record";
      t.edition = i == 2 ? "Deluxe" : "";
      t.releaseKey = QStringList{"zulu-original", "zulu-original",
                                 "alpha-deluxe", "unknown", "other"}[i];
      t.path = "/fictional-library/" +
               QStringList{"First/second.flac", "First/Disc 1/first.flac",
                           "Second/deluxe.flac", "Second/uncredited.flac",
                           "Third/other.flac"}[i];
      t.genre = i < 2 ? "Jazz" : "Ambient";
      t.year = 2000 + i;
      t.disc = 1;
      t.track = i == 0 ? 2 : 1;
      t.duration = 180;
      t.favorite = i == 1 || i == 2;
      t.plays = i == 0 ? 1 : 0;
      t.position = i == 1 ? 15 : 0;
      tracks << t;
    }
    auto ids = db.import(tracks, false);
    db.createPlaylist("Repeated List", {ids[2], ids[0], ids[2]});
    db.createPlaylist("Smart Alpha", {}, {{"search", "artist:Alpha"}});
    db.saveCollection("Weekend", {"zulu-original"});
    db.saveCollection("Deluxe", {"alpha-deluxe"});
    MainWindow window(db, true);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QTreeWidget *sidebar = nullptr;
    for (auto tree : window.findChildren<QTreeWidget *>())
      if (tree->accessibleName() == "Library sidebar")
        sidebar = tree;
    auto groups = window.findChild<QTreeWidget *>("browseGroups");
    auto heading = window.findChild<QLabel *>("viewHeading");
    QVERIFY(sidebar && groups && heading);
    auto visibleIds = [&] {
      QVector<Id> result;
      auto model = window.trackTable()->model();
      for (int row = 0; row < model->rowCount(); ++row)
        result << model->index(row, 0).data(Qt::UserRole).toLongLong();
      return result;
    };
    auto navigate = [&](const QString &name, bool keyboard = false) {
      auto found =
          sidebar->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
      QCOMPARE(found.size(), 1);
      sidebar->scrollToItem(found[0]);
      if (keyboard) {
        sidebar->setCurrentItem(found[0]);
        sidebar->setFocus();
        QTest::keyClick(sidebar, Qt::Key_Return);
      } else
        QTest::mouseClick(sidebar->viewport(), Qt::LeftButton, Qt::NoModifier,
                          sidebar->visualItemRect(found[0]).center());
      QCoreApplication::processEvents();
    };
    auto chooseGroup = [&](const QString &key) {
      QTreeWidgetItem *item = nullptr;
      for (int row = 1; row < groups->topLevelItemCount(); ++row)
        if (groups->topLevelItem(row)->data(0, Qt::UserRole).toString() == key)
          item = groups->topLevelItem(row);
      QVERIFY(item);
      groups->scrollToItem(item);
      QTest::mouseClick(groups->viewport(), Qt::LeftButton, Qt::NoModifier,
                        groups->visualItemRect(item).center());
      QCoreApplication::processEvents();
    };
    QCOMPARE(visibleIds(), ids);
    QCOMPARE(sidebar->currentItem()->text(0), "Music");
    QVERIFY(groups->isHidden());
    navigate("Artists");
    QVERIFY(groups->isVisible());
    QVERIFY(heading->text().startsWith("Artists"));
    QCOMPARE(groups->topLevelItemCount(), 5);
    chooseGroup("zulu");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    QCOMPARE(groups->currentItem()->text(1), "2");
    for (auto list : window.findChildren<QListWidget *>())
      if (list->accessibleName() == "Album filter") {
        QCOMPARE(list->count(), 2);
        QCOMPARE(list->item(1)->text(), "Shared Title");
      }
    window.refresh();
    QCOMPARE(sidebar->currentItem()->text(0), "Artists");
    QCOMPARE(groups->currentItem()->data(0, Qt::UserRole).toString(), "zulu");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/artists-browser.png"));
    chooseGroup("");
    QCOMPARE(visibleIds(), QVector<Id>({ids[3]}));
    chooseGroup("all");
    QCOMPARE(visibleIds(), QVector<Id>({ids[4]}));
    chooseGroup("zulu");
    for (auto combo : window.findChildren<QComboBox *>())
      if (combo->accessibleName() == "Search scope")
        combo->setCurrentIndex(0);
    window.searchField()->setText("Other");
    QTRY_COMPARE(visibleIds(), QVector<Id>({ids[4]}));
    QVERIFY(groups->isHidden());
    QCOMPARE(heading->text(), "Search results · Entire library");
    window.searchField()->clear();
    QTRY_COMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    QVERIFY(groups->isVisible());
    for (auto combo : window.findChildren<QComboBox *>())
      if (combo->accessibleName() == "Search scope")
        combo->setCurrentIndex(1);
    window.searchField()->setText("Other");
    QTRY_VERIFY(visibleIds().isEmpty());
    navigate("Music");
    QCOMPARE(visibleIds(), ids);
    QVERIFY(window.searchField()->text().isEmpty());
    QVERIFY(groups->isHidden());
    navigate("Albums", true);
    auto split = window.findChild<QCheckBox *>("splitAlbumsByArtist");
    QVERIFY(split && split->isVisible());
    QVERIFY(!split->isChecked());
    QCOMPARE(groups->topLevelItemCount(), 4);
    QTest::mouseClick(split, Qt::LeftButton);
    QCOMPARE(groups->topLevelItemCount(), 5);
    chooseGroup("zulu-original");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    chooseGroup("alpha-deluxe");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2]}));
    QVERIFY(groups->currentItem()->text(0).contains("Deluxe"));
    window.resize(850, 650);
    QTest::qWait(100);
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/albums-browser-small.png"));
    for (auto edit : window.findChildren<QLineEdit *>())
      if (edit->accessibleName() == "Year filter")
        edit->setText("1900");
    QTRY_VERIFY(visibleIds().isEmpty());
    navigate("Music");
    QCOMPARE(visibleIds(), ids);
    navigate("Favorites");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[2]}));
    navigate("Never Played");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[2], ids[3], ids[4]}));
    navigate("Unfinished");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1]}));
    navigate("Not in Playlists");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[3], ids[4]}));
    navigate("Folders");
    chooseGroup("/fictional-library/First");
    QCOMPARE(visibleIds(), QVector<Id>({ids[0], ids[1]}));
    QCOMPARE(groups->currentItem()->text(1), "2");
    navigate("/fictional-library/Second");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2], ids[3]}));
    QVERIFY(groups->isHidden());
    navigate("Album Collections");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2], ids[1], ids[0]}));
    chooseGroup("Weekend");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    navigate("Deluxe");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2]}));
    navigate("Repeated List");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2], ids[0], ids[2]}));
    navigate("Smart Alpha");
    QCOMPARE(visibleIds(), QVector<Id>({ids[2]}));
    navigate("Artists");
    QCOMPARE(window.searchField()->text(), "Other");
    window.searchField()->clear();
    QTRY_COMPARE(visibleIds().size(), 2);
    navigate("Now Playing (0)");
    QVERIFY(visibleIds().isEmpty());
    navigate("Artists");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    for (const auto &name : {"History", "Playlists", "Smart Playlists"}) {
      QString opened;
      QTimer::singleShot(50, [&] {
        auto dialog =
            qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (dialog) {
          opened = dialog->windowTitle();
          dialog->reject();
        }
      });
      navigate(name);
      QCOMPARE(opened, QString(name) == "History" ? "Private Listening History"
                                                  : "Manage Playlists");
      QCOMPARE(sidebar->currentItem()->text(0), "Artists");
      QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0]}));
    }
    db.setSetting("startup", "Last local session");
    window.close();
    MainWindow reopened(db, true);
    auto restored = reopened.findChild<QTreeWidget *>("browseGroups");
    QCOMPARE(restored->currentItem()->data(0, Qt::UserRole).toString(), "zulu");
    QCOMPARE(reopened.trackTable()->model()->rowCount(), 2);
    QCOMPARE(reopened.trackTable()
                 ->model()
                 ->index(0, 0)
                 .data(Qt::UserRole)
                 .toLongLong(),
             ids[1]);
    QVERIFY(!reopened.engine().playing());
    reopened.close();
  }
  void albumGrouping() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    const QStringList files{"mp3-vbr.mp3", "vorbis.ogg", "opus.opus",
                            "native.flac", "integer.wav"};
    for (int i = 0; i < files.size(); ++i) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          files[i]);
      auto t = decoder.metadata();
      t.title = QStringList{"Second Song", "First Song", "Disc Two",
                            "Bonus Song", "Other Song"}[i];
      t.artist = i == 0 || i == 2 ? "Red" : i == 4 ? "Other" : "Blue";
      t.albumArtist = t.artist;
      t.album = i == 4 ? "Other Record" : "One Record";
      t.edition = i == 3 ? "Deluxe" : "";
      t.releaseKey =
          QStringList{"a-red", "b-blue", "a-red", "c-deluxe", "d-other"}[i];
      t.disc = i == 2 ? 2 : 1;
      t.track = i == 0 ? 2 : 1;
      tracks << t;
    }
    const auto ids = db.import(tracks);
    // An existing profile previously selected the Blue release in Albums.
    db.setSetting("startup", "Last local session");
    db.setSetting("lastView", "Albums");
    db.setSetting("lastBrowseFiltered", true);
    db.setSetting("lastBrowseValue", "b-blue");
    MainWindow window(db, true);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    auto groups = window.findChild<QTreeWidget *>("browseGroups");
    auto split = window.findChild<QCheckBox *>("splitAlbumsByArtist");
    QVERIFY(groups && split && split->isVisible());
    auto visibleIds = [&] {
      QVector<Id> result;
      auto model = window.trackTable()->model();
      for (int row = 0; row < model->rowCount(); ++row)
        result << model->index(row, 0).data(Qt::UserRole).toLongLong();
      return result;
    };
    auto choose = [&](const QString &label) {
      auto items = groups->findItems(label, Qt::MatchExactly);
      QCOMPARE(items.size(), 1);
      groups->scrollToItem(items[0]);
      QTest::mouseClick(groups->viewport(), Qt::LeftButton, Qt::NoModifier,
                        groups->visualItemRect(items[0]).center());
    };
    QVERIFY(!split->isChecked());
    QCOMPARE(groups->headerItem()->text(0), "Album");
    QCOMPARE(groups->headerItem()->text(1), "Artists");
    QCOMPARE(groups->headerItem()->text(2), "Tracks");
    QCOMPARE(groups->topLevelItemCount(), 4);
    QCOMPARE(groups->currentItem()->text(0), "One Record");
    QCOMPARE(groups->currentItem()->text(1), "Red, Blue");
    QCOMPARE(groups->currentItem()->toolTip(1), "Red, Blue");
    QCOMPARE(groups->currentItem()->text(2), "3");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0], ids[2]}));
    choose("One Record · Deluxe");
    QCOMPARE(groups->currentItem()->text(1), "Blue");
    QCOMPARE(visibleIds(), QVector<Id>({ids[3]}));
    choose("One Record");
    QTest::mouseClick(split, Qt::LeftButton);
    QVERIFY(split->isChecked());
    QCOMPARE(groups->topLevelItemCount(), 5);
    QCOMPARE(groups->headerItem()->text(0), "Album / artist");
    QCOMPARE(groups->columnCount(), 2);
    choose("One Record · Blue");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1]}));
    QTest::mouseClick(split, Qt::LeftButton);
    QCOMPARE(groups->currentItem()->text(0), "One Record");
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0], ids[2]}));
    window.refresh();
    QCOMPARE(visibleIds(), QVector<Id>({ids[1], ids[0], ids[2]}));
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/albums-artists-normal.png"));
    window.resize(850, 650);
    QTest::qWait(100);
    QVERIFY(window.grab().save(
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
        "/albums-combined.png"));
    window.trackTable()->selectRow(0);
    window.trackTable()->setFocus();
    window.findChild<QPushButton *>("addAllNowPlaying")->click();
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
    std::array<float, 2048> samples;
    const QVector<Id> ordered{ids[1], ids[0], ids[2]};
    for (int item = 0; item < ordered.size(); ++item) {
      QCOMPARE(window.engine().currentItem(), item);
      QVERIFY(window.engine().playing());
      QTRY_VERIFY(window.findChild<QLabel *>("nowPlaying")
                      ->text()
                      .startsWith(db.track(ordered[item]).title));
      QElapsedTimer timer;
      timer.start();
      while (window.engine().playing() &&
             window.engine().currentItem() == item && timer.elapsed() < 5000) {
        if (window.engine().bufferedFrames() >= 1024 ||
            window.engine().decodingFinished())
          window.engine().render(samples.data(), 1024);
        QCoreApplication::processEvents();
        QTest::qWait(1);
      }
      QVERIFY2(timer.elapsed() < 5000,
               "Compilation playback did not reach the next boundary");
    }
    QTRY_VERIFY(!window.engine().playing());
    QTest::qWait(100);
    QCOMPARE(window.engine().bufferedFrames(), 0);
    window.close();
    for (int i = 0; i < ids.size(); ++i) {
      const auto saved = db.track(ids[i]);
      QCOMPARE(saved.releaseKey, tracks[i].releaseKey);
      QCOMPARE(saved.album, tracks[i].album);
      QCOMPARE(saved.artist, tracks[i].artist);
      QCOMPARE(saved.albumArtist, tracks[i].albumArtist);
      QCOMPARE(saved.plays, i < 3 ? 1 : 0);
    }
    {
      MainWindow reopened(db, true);
      auto option = reopened.findChild<QCheckBox *>("splitAlbumsByArtist");
      auto restored = reopened.findChild<QTreeWidget *>("browseGroups");
      QVERIFY(!option->isChecked());
      QCOMPARE(restored->currentItem()->text(0), "One Record");
      QCOMPARE(reopened.trackTable()->model()->rowCount(), 3);
      QCOMPARE(restored->currentItem()->text(1), "Red, Blue");
      const auto originalFirst = db.track(ids[0]);
      const auto originalLast = db.track(ids[2]);
      auto changed = originalFirst;
      changed.artist = " blue ";
      db.update(changed, false);
      reopened.refresh();
      QCOMPARE(restored->currentItem()->text(1), "Blue, Red");
      changed = originalLast;
      changed.artist.clear(); // Fall back to the album artist when necessary.
      db.update(changed, false);
      reopened.refresh();
      QCOMPARE(restored->currentItem()->text(1), "Blue, Red");
      changed.albumArtist.clear();
      db.update(changed, false);
      reopened.refresh();
      QCOMPARE(restored->currentItem()->text(1), "Blue, Unknown artist");
      db.update(originalFirst, false);
      changed = originalLast;
      changed.removed = true;
      db.update(changed, false);
      reopened.refresh();
      QCOMPARE(restored->currentItem()->text(1), "Blue, Red"); // Tied counts.
      QCOMPARE(restored->currentItem()->text(2), "2");
      db.update(originalLast, false);
      reopened.refresh();
      QCOMPARE(restored->currentItem()->text(1), "Red, Blue");
      // Inconsistent release metadata must not pull a different title into
      // the selected album. Grouping is a presentation choice.
      const auto other = db.track(ids[4]);
      auto sharedKey = other;
      sharedKey.releaseKey = tracks[0].releaseKey;
      db.update(sharedKey, false);
      reopened.refresh();
      QCOMPARE(reopened.trackTable()->model()->rowCount(), 3);
      auto otherAlbum = restored->findItems("Other Record", Qt::MatchExactly);
      QCOMPARE(otherAlbum.size(), 1);
      QCOMPARE(otherAlbum[0]->text(1), "Other");
      restored->setCurrentItem(otherAlbum[0]);
      QCOMPARE(reopened.trackTable()->model()->rowCount(), 1);
      QCOMPARE(reopened.trackTable()
                   ->model()
                   ->index(0, 0)
                   .data(Qt::UserRole)
                   .toLongLong(),
               ids[4]);
      db.update(other, false);
      reopened.refresh();
      auto originalAlbum = restored->findItems("One Record", Qt::MatchExactly);
      QCOMPARE(originalAlbum.size(), 1);
      restored->setCurrentItem(originalAlbum[0]);
      option->setChecked(true);
      QCOMPARE(restored->currentItem()->text(0), "One Record · Blue");
      QCOMPARE(reopened.trackTable()->model()->rowCount(), 1);
      reopened.close();
    }
    MainWindow splitRestored(db, true);
    QVERIFY(splitRestored.findChild<QCheckBox *>("splitAlbumsByArtist")
                ->isChecked());
    QCOMPARE(splitRestored.findChild<QTreeWidget *>("browseGroups")
                 ->currentItem()
                 ->text(0),
             "One Record · Blue");
    QCOMPARE(splitRestored.trackTable()->model()->rowCount(), 1);
    QVERIFY(!splitRestored.engine().playing());
    splitRestored.close();
  }
  void playFromDisplayedTrack_data() {
    QTest::addColumn<bool>("playlist");
    QTest::addColumn<int>("selectionCount");
    QTest::addColumn<bool>("shuffled");
    QTest::newRow("library-single-song") << false << 1 << false;
    QTest::newRow("repeated-playlist-occurrence") << true << 1 << false;
    QTest::newRow("multiple-selected-tracks") << false << 2 << false;
    QTest::newRow("no-implicit-population") << false << 0 << false;
    QTest::newRow("normal-playlist-shuffle") << true << 1 << true;
  }
  void playFromDisplayedTrack() {
    QFETCH(bool, playlist);
    QFETCH(int, selectionCount);
    QFETCH(bool, shuffled);
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (auto file : {"mp3-vbr.mp3", "vorbis.ogg", "opus.opus"}) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          file);
      auto t = decoder.metadata();
      t.title = QString("Song %1").arg(tracks.size());
      t.artist.clear();
      tracks << t;
    }
    auto ids = db.import(tracks);
    QVector<Id> displayed =
        playlist ? QVector<Id>{ids[0], ids[1], ids[0], ids[2]} : ids;
    auto list = db.createPlaylist("Repeated Entries", displayed);
    if (shuffled)
      db.setSetting("playlistShuffle/" + QString::number(list),
                    int(Shuffle::Once));
    MainWindow window(db, true);
    window.show();
    auto table = window.trackTable();
    if (playlist)
      visit(window, "Playlist", list);
    if (selectionCount == 1)
      table->selectRow(playlist ? 2 : 1);
    if (selectionCount == 2)
      for (int row : {0, 2})
        table->selectionModel()->select(table->model()->index(row, 0),
                                        QItemSelectionModel::Select |
                                            QItemSelectionModel::Rows);
    window.playSelection();
    if (selectionCount == 0) {
      QVERIFY(!window.engine().playing());
      visit(window, "Now Playing");
      QCOMPARE(table->model()->rowCount(), 0);
      window.close();
      return;
    }
    QVector<Id> expected = playlist ? (shuffled ? displayed : displayed.mid(2))
                           : selectionCount == 1 ? QVector<Id>{ids[1]}
                                                 : QVector<Id>{ids[0], ids[2]};
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
    QVector<Id> heard;
    int prior = -1;
    std::array<float, 2048> samples;
    QElapsedTimer timer;
    timer.start();
    while (window.engine().playing() && timer.elapsed() < 15000) {
      int item = window.engine().currentItem();
      if (item != prior) {
        QTest::qWait(70);
        prior = item;
        auto title = window.findChild<QLabel *>("nowPlaying")->text();
        for (Id id : ids)
          if (title == db.track(id).title) {
            heard << id;
            break;
          }
      }
      if (window.engine().bufferedFrames() >= 1024 ||
          window.engine().decodingFinished())
        window.engine().render(samples.data(), 1024);
      QTest::qWait(1);
    }
    QVERIFY(timer.elapsed() < 15000);
    QTest::qWait(100);
    if (shuffled) {
      QCOMPARE(heard.first(), ids[0]);
      auto sorted = heard;
      std::sort(sorted.begin(), sorted.end());
      auto want = expected;
      std::sort(want.begin(), want.end());
      QCOMPARE(sorted, want);
    } else
      QCOMPARE(heard, expected);
    visit(window, "Now Playing");
    QCOMPARE(table->model()->rowCount(), 0);
    QCOMPARE(db.resolve(list), displayed);
    window.close();
    for (Id id : ids)
      QCOMPARE(db.track(id).plays, heard.count(id));
  }
  void visualizerControlsAndPlayback() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    db.setSetting("visualPresets",
                  QJsonObject{{"Old violet", QJsonObject{{"scene", 1},
                                                         {"palette", 1},
                                                         {"speed", .5},
                                                         {"intensity", .4},
                                                         {"reduced", true}}}});
    Decoder decoder(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                    "/native.flac");
    db.import({decoder.metadata()});
    MainWindow w(db, true);
    w.show();
    w.trackTable()->selectRow(0);
    w.playSelection();
    const auto evidence =
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR);
    Visualizer visual(w.engine(), true, nullptr, &db);
    visual.setAttribute(Qt::WA_DeleteOnClose, false);
    visual.show();
    visual.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&visual));
    auto scene = visual.findChild<QComboBox *>("visualScene"),
         palette = visual.findChild<QComboBox *>("visualPalette"),
         mood = visual.findChild<QComboBox *>("visualMood");
    auto intensity = visual.findChild<QDoubleSpinBox *>("visualIntensity");
    auto speed = visual.findChild<QDoubleSpinBox *>("visualSpeed");
    auto reduced = visual.findChild<QCheckBox *>("visualReduced");
    auto journey = visual.findChild<QCheckBox *>("visualJourney");
    auto favorites = visual.findChild<QComboBox *>("visualFavorites");
    auto controls = visual.findChild<QWidget *>("visualControls");
    auto canvas = visual.findChild<QWidget *>("visualCanvas");
    QCOMPARE(scene->count(), 6);
    favorites->setCurrentText("Old violet");
    QCOMPARE(visual.configuration().scene, 1);
    QCOMPARE(palette->currentIndex(), 1);
    QVERIFY(!journey->isChecked());
    QVERIFY(reduced->isChecked());
    reduced->setChecked(false);
    journey->setChecked(true);
    for (int id = 3; id < 6; ++id) {
      scene->setCurrentIndex(scene->findData(id));
      QCOMPARE(palette->currentText(), scenePalettes(id).first());
      mood->setCurrentIndex(0);
      QCOMPARE(intensity->value(), .35);
      mood->setCurrentIndex(2);
      QCOMPARE(intensity->value(), 1.);
      mood->setCurrentIndex(1);
      QCOMPARE(intensity->value(), .7);
      QTest::qWait(100);
      QVERIFY(!visual.currentFrame().isNull());
      QVERIFY(visual.grab().save(evidence +
                                 QString("/visual-window-%1.png").arg(id)));
    }
    intensity->setValue(.55);
    QCOMPARE(mood->currentText(), QString("Custom intensity"));
    scene->setCurrentIndex(scene->findData(4));
    palette->setCurrentIndex(1);
    speed->setValue(.8);
    journey->setChecked(false);
    reduced->setChecked(true);
    auto expected = visual.configuration().json();
    QTimer::singleShot(50, [] {
      for (auto widget : QApplication::topLevelWidgets())
        if (auto dialog = qobject_cast<QInputDialog *>(widget)) {
          dialog->setTextValue("The Night Drive");
          dialog->accept();
        }
    });
    visual.findChild<QPushButton *>("saveVisualFavorite")->click();
    QCOMPARE(db.setting("visualPresets")
                 .toObject()
                 .value("The Night Drive")
                 .toObject(),
             expected);
    scene->setCurrentIndex(scene->findData(3));
    favorites->setCurrentText("Old violet");
    favorites->setCurrentText("The Night Drive");
    QCOMPARE(visual.configuration().json(), expected);
    auto checkBounds = [&] {
      for (auto child : controls->findChildren<QWidget *>()) {
        if (!child->isVisible() || child->isWindow() ||
            !(qobject_cast<QAbstractButton *>(child) ||
              qobject_cast<QComboBox *>(child) ||
              qobject_cast<QDoubleSpinBox *>(child)))
          continue;
        for (auto parent = child->parentWidget(); parent;
             parent = parent->parentWidget()) {
          QVERIFY2(parent->rect().contains(
                       QRect(child->mapTo(parent, QPoint()), child->size())),
                   qPrintable(child->objectName() + " clipped by " +
                              parent->objectName()));
          if (parent == &visual)
            break;
        }
      }
      QVERIFY(canvas->height() >= 180);
    };
    visual.resize(620, 650);
    QTest::qWait(150);
    checkBounds();
    QVERIFY(visual.grab().save(evidence + "/visual-controls-narrow.png"));
    auto font = visual.font();
    font.setPointSize(20);
    visual.setFont(font);
    QTest::qWait(150);
    QCOMPARE(scene->font().pointSize(), 20);
    QVERIFY(scene->width() >=
            scene->fontMetrics().horizontalAdvance(scene->currentText()) + 32);
    QVERIFY(journey->width() >=
            journey->fontMetrics().horizontalAdvance(journey->text()) + 24);
    checkBounds();
    QVERIFY(visual.grab().save(evidence + "/visual-controls-large-text.png"));
    // A control may own keyboard focus; window shortcuts must still work.
    visual.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&visual));
    scene->setFocus();
    QTRY_VERIFY(scene->hasFocus());
    QTest::keyClick(scene, Qt::Key_F);
    QTRY_VERIFY(visual.isFullScreen());
    QTRY_VERIFY(!controls->isVisible());
    QTest::keyClick(&visual, Qt::Key_H);
    QTRY_VERIFY(controls->isVisible());
    QTest::keyClick(&visual, Qt::Key_H);
    QTRY_VERIFY(!controls->isVisible());
    QVERIFY(visual.grab().save(evidence + "/visual-fullscreen.png"));
    QTest::keyClick(&visual, Qt::Key_Escape);
    QTRY_VERIFY(!visual.isFullScreen());
    QVERIFY(visual.isVisible());
    w.engine().pause();
    w.engine().seek(.4);
    QTest::qWait(100);
    QVERIFY(visual.isVisible());
    auto before = visual.currentFrame();
    QTest::qWait(150);
    QVERIFY(visual.currentFrame() != before);
    visual.close();
    QCOMPARE(db.setting("ambientScene").toObject(), expected);
    Visualizer reopened(w.engine(), true, nullptr, &db);
    reopened.setAttribute(Qt::WA_DeleteOnClose, false);
    reopened.show();
    QCOMPARE(reopened.configuration().json(), expected);
    reopened.close();
    // All reactive scenes run concurrently with the real decoder/PCM callback.
    w.engine().play();
    Visualizer reactive(w.engine(), false, nullptr, &db);
    reactive.setAttribute(Qt::WA_DeleteOnClose, false);
    reactive.show();
    QVERIFY(!reactive.ambient());
    QCOMPARE(reactive.configuration().scene, 3);
    QJsonArray frames;
    auto selector = reactive.findChild<QComboBox *>("visualScene");
    for (int id = 3; id < 6; ++id) {
      selector->setCurrentIndex(selector->findData(id));
      double at = w.engine().position();
      renderUntil(w, [&] { return w.engine().position() >= at + .35; });
      QTest::qWait(80);
      QVERIFY(reactive.isVisible());
      QVERIFY(!reactive.currentFrame().isNull());
      QVERIFY(w.engine().energy() > 0);
      QVERIFY(w.engine().visualFeatures()[0] > 0);
      frames << QJsonObject{{"scene", sceneName(id)},
                            {"frameMs", reactive.lastFrameMilliseconds()},
                            {"width", reactive.currentFrame().width()},
                            {"height", reactive.currentFrame().height()},
                            {"position", w.engine().position()}};
      QVERIFY(reactive.currentFrame().save(
          evidence + QString("/visual-reactive-%1.png").arg(id)));
    }
    renderUntil(w, [&] { return !w.engine().playing(); });
    QTRY_VERIFY(!reactive.isVisible());
    Library readonly(db.profilePath(), false, true);
    Visualizer readOnlyVisual(w.engine(), true, nullptr, &readonly);
    readOnlyVisual.setAttribute(Qt::WA_DeleteOnClose, false);
    readOnlyVisual.show();
    QVERIFY(!readOnlyVisual.findChild<QPushButton *>("saveVisualFavorite")
                 ->isEnabled());
    readOnlyVisual.findChild<QComboBox *>("visualScene")->setCurrentIndex(0);
    readOnlyVisual.close();
    QCOMPARE(db.setting("ambientScene").toObject(), expected);
    QFile out(evidence + "/visual-ui.json");
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(QJsonDocument(QJsonObject{{"reactiveFrames", frames},
                                        {"ambientDuringPauseAndSeek", true},
                                        {"legacyPreset", true},
                                        {"presetReopen", true},
                                        {"fullscreenKeyboard", true},
                                        {"closesAtLocalEOF", true},
                                        {"readOnlyPreserved", true},
                                        {"layouts", true}})
                  .toJson());
    w.close();
  }
  void consumingQueueAndInterruption() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (auto file : {"native.flac", "vorbis.ogg", "opus.opus"}) {
      Decoder d(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                "/" + file);
      auto t = d.metadata();
      t.title = QString("Queue Song %1").arg(tracks.size());
      t.artist.clear();
      tracks << t;
    }
    auto ids = db.import(tracks);
    MainWindow w(db, true);
    w.show();
    auto table = w.trackTable();
    QVERIFY(!w.findChild<QPushButton *>("addSelectedNowPlaying")->isEnabled());
    table->selectRow(0);
    w.findChild<QPushButton *>("addSelectedNowPlaying")->click();
    renderUntil(w, [&] { return w.engine().position() >= .8; });
    table->selectRow(1);
    w.playSelection(); // New head, interrupted first song remains next.
    visit(w, "Now Playing");
    QCOMPARE(visible(w), QVector<Id>({ids[1], ids[0]}));
    auto headKey =
        table->model()->index(0, 0).data(Qt::UserRole + 1).toString();
    renderUntil(w, [&] { return w.engine().currentItem() == 1; });
    QCOMPARE(visible(w), QVector<Id>({ids[0]}));
    QVERIFY(w.engine().position() >= .8);
    w.findChild<QPushButton *>("undoNowPlaying")
        ->click(); // Does not resurrect the completed song.
    QCOMPARE(visible(w), QVector<Id>({ids[0]}));
    QVERIFY(table->model()->index(0, 0).data(Qt::UserRole + 1).toString() !=
            headKey);
    w.findChild<QAction *>("Play / Pause")->trigger();
    QVERIFY(!w.engine().playing());
    visit(w, "Music");
    table->selectRow(2);
    w.findChild<QPushButton *>("addAllNowPlaying")->click();
    QVERIFY(!w.engine().playing());
    visit(w, "Now Playing");
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[0], ids[1], ids[2]}));
    QVERIFY(table->model()->index(0, 0).data(Qt::UserRole + 1) !=
            table->model()->index(1, 0).data(Qt::UserRole + 1));
    {
      std::unique_ptr<QMimeData> mime(table->model()->mimeData(
          {table->model()->index(2, 0), table->model()->index(3, 0)}));
      auto point = table->visualRect(table->model()->index(1, 0)).center();
      QDragEnterEvent enter(point, Qt::MoveAction, mime.get(), Qt::LeftButton,
                            Qt::NoModifier);
      QApplication::sendEvent(table->viewport(), &enter);
      QVERIFY(enter.isAccepted());
      QDropEvent drop(point, Qt::MoveAction, mime.get(), Qt::LeftButton,
                      Qt::NoModifier);
      QApplication::sendEvent(table->viewport(), &drop);
      QVERIFY(drop.isAccepted());
      QCOMPARE(visible(w), QVector<Id>({ids[0], ids[1], ids[2], ids[0]}));
      w.findChild<QPushButton *>("undoNowPlaying")->click();
      QCOMPARE(visible(w), QVector<Id>({ids[0], ids[0], ids[1], ids[2]}));
    }
    table->selectRow(3);
    w.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w));
    table->setFocus();
    QTRY_VERIFY(table->hasFocus());
    QVERIFY(w.findChild<QAction *>("Move Queue Selection Up")->isEnabled());
    QTest::keyClick(table, Qt::Key_Up, Qt::AltModifier);
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[0], ids[2], ids[1]}));
    table->clearSelection();
    for (int row : {1, 2})
      table->selectionModel()->select(table->model()->index(row, 0),
                                      QItemSelectionModel::Select |
                                          QItemSelectionModel::Rows);
    w.findChild<QPushButton *>("moveNowPlayingDown")->click();
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[1], ids[0], ids[2]}));
    w.findChild<QPushButton *>("removeNowPlaying")->click();
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[1]}));
    w.findChild<QPushButton *>("undoNowPlaying")->click();
    QCOMPARE(table->model()->rowCount(), 4);
    table->selectRow(0);
    QVERIFY(!w.findChild<QPushButton *>("moveNowPlayingDown")->isEnabled());
    w.findChild<QPushButton *>("removeNowPlaying")->click();
    QVERIFY(!w.engine().playing());
    QCOMPARE(visible(w), QVector<Id>({ids[1], ids[0], ids[2]}));
    w.findChild<QPushButton *>("resumeNowPlaying")->click();
    QVERIFY(w.engine().playing());
    table->selectRow(0);
    w.findChild<QPushButton *>("removeNowPlaying")->click();
    QVERIFY(w.engine().playing());
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[2]}));
    w.findChild<QPushButton *>("clearNowPlaying")->click();
    QVERIFY(!w.engine().playing());
    QCOMPARE(table->model()->rowCount(), 0);
    w.findChild<QPushButton *>("undoNowPlaying")->click();
    QCOMPARE(table->model()->rowCount(), 2);
    QVERIFY(!w.engine().playing());
    for (auto combo : w.findChildren<QComboBox *>())
      if (combo->accessibleName() == "Shuffle mode" ||
          combo->accessibleName() == "Repeat mode")
        QVERIFY(!combo->isEnabled());
    w.findChild<QPushButton *>("resumeNowPlaying")->click();
    renderUntil(w, [&] { return !w.engine().playing(); });
    QCOMPARE(table->model()->rowCount(), 0);
    w.findChild<QPushButton *>("undoNowPlaying")->click();
    QVERIFY(!visible(w).contains(ids[2])); // A completed occurrence stays
                                           // consumed, even across clear/undo.
    QCOMPARE(db.select(), ids);
    for (const auto &t : tracks)
      QVERIFY(QFile::exists(t.path));
    w.close();
  }

  void independentSourcesAndPlaylistReveal() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (auto file : {"native.flac", "vorbis.ogg"}) {
      Decoder d(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                "/" + file);
      auto t = d.metadata();
      t.title = QString("Source %1").arg(tracks.size());
      t.artist.clear();
      tracks << t;
    }
    auto ids = db.import(tracks);
    QVector<Id> many;
    for (int i = 0; i < 220; ++i)
      many << ids[i % 2];
    auto list = db.createPlaylist("Long Repeated Playlist", many);
    MainWindow w(db, true);
    w.show();
    auto table = w.trackTable();
    table->selectRow(0);
    w.playSelection();
    renderUntil(w, [&] { return w.engine().position() >= .5; });
    visit(w, "Playlist", list);
    table->selectRow(180);
    w.playSelection();
    renderUntil(w, [&] { return w.engine().position() >= .6; });
    auto currentKey = table->model()->index(180, 0).data(Qt::UserRole + 1);
    visit(w, "Music");
    w.findChild<QPushButton *>("addAllNowPlaying")->click();
    QVERIFY(w.findChild<QLabel *>("playbackSource")
                ->text()
                .contains("Long Repeated Playlist"));
    visit(w, "Now Playing");
    QCOMPARE(visible(w), QVector<Id>({ids[0], ids[0], ids[1]}));
    QVERIFY(w.engine().playing());
    visit(w, "Playlist", list);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
    QCOMPARE(table->selectionModel()->selectedRows()[0].data(Qt::UserRole + 1),
             currentKey);
    QVERIFY(table->viewport()->rect().intersects(
        table->visualRect(table->model()->index(180, 0))));
    w.searchField()->setText("title:\"Source 1\"");
    QTRY_COMPARE(table->model()->rowCount(), 110);
    visit(w, "Artists");
    visit(w, "Playlist", list);
    QCOMPARE(table->model()->rowCount(), 220);
    QVERIFY(w.searchField()->text().isEmpty());
    QCOMPARE(table->selectionModel()->selectedRows()[0].row(), 180);
    table->selectRow(185);
    auto scroll = table->verticalScrollBar()->value();
    renderUntil(w, [&] { return w.engine().currentItem() == 1; });
    QCOMPARE(table->selectionModel()->selectedRows()[0].row(), 185);
    QCOMPARE(table->verticalScrollBar()->value(), scroll);
    QVERIFY(table->model()->index(181, 0).data(Qt::UserRole + 2).toBool());
    visit(w, "Now Playing");
    w.findChild<QPushButton *>("resumeNowPlaying")->click();
    QVERIFY(w.engine().position() >= .5);
    QVERIFY(w.engine().playing());
    visit(w, "Playlist", list);
    QVERIFY(w.findChild<QPushButton *>("resumePlaylist")->isVisible());
    w.findChild<QPushButton *>("resumePlaylist")->click();
    QVERIFY(w.engine().playing());
    QCOMPARE(w.findChild<QLabel *>("playbackSource")->text(),
             QString("Playing: Long Repeated Playlist"));
    QCOMPARE(db.resolve(list), many);
    QString currentKeyAfterResume;
    for (int row = 0; row < table->model()->rowCount(); ++row)
      if (table->model()->index(row, 0).data(Qt::UserRole + 2).toBool())
        currentKeyAfterResume =
            table->model()->index(row, 0).data(Qt::UserRole + 1).toString();
    QVERIFY(!currentKeyAfterResume.isEmpty());
    auto header = table->horizontalHeader();
    QTest::mouseClick(
        header->viewport(), Qt::LeftButton, Qt::NoModifier,
        QPoint(header->sectionViewportPosition(0) + 20, header->height() / 2));
    visit(w, "Music");
    visit(w, "Playlist", list);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
    auto revealed = table->selectionModel()->selectedRows()[0];
    QCOMPARE(revealed.data(Qt::UserRole + 1).toString(), currentKeyAfterResume);
    QVERIFY(table->viewport()->rect().intersects(table->visualRect(revealed)));
    w.close();
    MainWindow reopened(db, true);
    reopened.show();
    QCOMPARE(visible(reopened), QVector<Id>({ids[0], ids[0], ids[1]}));
    QVERIFY(!reopened.engine().playing());
    QVERIFY(reopened.findChild<QLabel *>("viewHeading")
                ->text()
                .startsWith("Now Playing"));
    QVERIFY(reopened.engine().position() >= .5);
    visit(reopened, "Playlist", list);
    reopened.findChild<QAction *>("Resume Playlist")->trigger();
    QVERIFY(reopened.engine().playing());
    reopened.close();
    // Render across boundaries without a UI timer tick, then switch or close.
    // The snapshot must follow the heard occurrence, never the stale row
    // marker.
    MainWindow boundary(db, true);
    boundary.show();
    visit(boundary, "Playlist", list);
    boundary.trackTable()->selectRow(0);
    boundary.playSelection();
    visit(boundary, "Now Playing");
    auto crossBoundary = [&] {
      QElapsedTimer elapsed;
      elapsed.start();
      std::array<float, 2048> samples;
      while (boundary.engine().currentItem() == 0 && elapsed.elapsed() < 5000) {
        if (boundary.engine().bufferedFrames() >= 1024 ||
            boundary.engine().decodingFinished())
          boundary.engine().render(samples.data(), 1024);
        else
          QThread::msleep(1);
      }
      QCOMPARE(boundary.engine().currentItem(), 1);
    };
    crossBoundary();
    boundary.findChild<QPushButton *>("resumeNowPlaying")->click();
    auto direct =
        db.setting("automaticSession").toObject()["direct"].toObject();
    QCOMPARE(direct["current"],
             direct["entries"].toArray()[1].toObject()["occurrence"]);
    QCOMPARE(direct["remaining"].toArray().size(), 218);
    QVERIFY(!direct["remaining"].toArray().contains(direct["current"]));
    boundary.findChild<QAction *>("Resume Playlist")->trigger();
    crossBoundary();
    boundary.close();
    direct = db.setting("automaticSession").toObject()["direct"].toObject();
    QCOMPARE(direct["current"],
             direct["entries"].toArray()[2].toObject()["occurrence"]);
    QCOMPARE(direct["remaining"].toArray().size(), 217);
  }

  void unifiedFiltersMemoryAndLayouts() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (auto file :
         {"native.flac", "vorbis.ogg", "opus.opus", "mp3-vbr.mp3"}) {
      Decoder d(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                "/" + file);
      auto t = d.metadata();
      int i = tracks.size();
      t.title = QString("Filter Song %1").arg(i);
      t.album = i < 3 ? "The Record" : "A Second Record";
      t.artist = i == 1 ? "Other Artist" : "The Band";
      t.genre = i == 2 ? "Rock" : "Jazz";
      t.albumArtist.clear();
      t.releaseKey = releaseIdentity(t);
      tracks << t;
    }
    auto ids = db.import(tracks);
    MainWindow w(db, true);
    w.show();
    visit(w, "Albums");
    auto table = w.trackTable();
    auto groups = w.findChild<QTreeWidget *>("browseGroups");
    auto facet = [&](QString name) {
      for (auto list : w.findChildren<QListWidget *>())
        if (list->accessibleName() == name + " filter")
          return list;
      return (QListWidget *)nullptr;
    };
    QVERIFY(!facet("Album")->isVisible());
    QVERIFY(facet("Artist")->isVisible());
    facet("Genre")->setCurrentItem(
        facet("Genre")->findItems("Jazz", Qt::MatchExactly).first());
    QTRY_COMPARE(table->model()->rowCount(), 3);
    facet("Artist")->setCurrentItem(
        facet("Artist")->findItems("The Band", Qt::MatchExactly).first());
    QTRY_COMPARE(table->model()->rowCount(), 2);
    QCOMPARE(groups->topLevelItemCount(), 3);
    groups->setCurrentItem(
        groups->findItems("The Record", Qt::MatchExactly).first());
    QCOMPARE(visible(w), QVector<Id>({ids[0]}));
    QCOMPARE(groups->topLevelItemCount(),
             3); // Other matching albums stay available.
    QVERIFY(w.findChild<QLabel *>("activeFilters")
                ->text()
                .startsWith("1 of 3 tracks match"));
    QVERIFY(w.findChild<QPushButton *>("showFullAlbum")->isVisible());
    table->selectRow(0);
    w.playSelection();
    QVERIFY(w.engine().playing());
    visit(w, "Artists");
    QVERIFY(!facet("Artist")->isVisible());
    visit(w, "Albums");
    QCOMPARE(visible(w), QVector<Id>({ids[0]}));
    QCOMPARE(facet("Genre")->currentItem()->text(), QString("Jazz"));
    QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
    QVERIFY(table->model()->index(0, 0).data(Qt::UserRole + 2).toBool());
    visit(w, "Now Playing");
    w.findChild<QPushButton *>("returnToSource")->click();
    QCOMPARE(visible(w), QVector<Id>({ids[0]}));
    QCOMPARE(groups->currentItem()->text(0), QString("The Record"));
    w.findChild<QPushButton *>("showFullAlbum")->click();
    QCOMPARE(table->model()->rowCount(), 3);
    QCOMPARE(facet("Genre")->currentRow(), 0);
    QCOMPARE(groups->currentItem()->text(0), QString("The Record"));
    auto evidence =
        qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR);
    QVERIFY(w.grab().save(evidence + "/now-playing-filtered-album.png"));
    w.resize(850, 650);
    QTest::qWait(100);
    QVERIFY(w.grab().save(evidence + "/now-playing-narrow.png"));
    auto actions = w.findChild<QWidget *>("libraryQueueActions");
    for (auto b : actions->findChildren<QPushButton *>())
      if (b->isVisible())
        QVERIFY2(actions->rect().contains(b->geometry()),
                 qPrintable(QString("%1: parent %2x%3, child x%4 y%5 %6x%7")
                                .arg(b->text())
                                .arg(actions->width())
                                .arg(actions->height())
                                .arg(b->x())
                                .arg(b->y())
                                .arg(b->width())
                                .arg(b->height())));
    QVERIFY(w.grab().save(evidence + "/now-playing-narrow.png"));
    visit(w, "Now Playing");
    QTest::qWait(50);
    QVERIFY(w.grab().save(evidence + "/now-playing-queue.png"));
    db.setSetting("textSize", 20);
    db.setSetting("rowHeight", 42);
    db.setSetting("startup", "Last local session");
    w.close();
    MainWindow large(db, true);
    large.show();
    large.resize(850, 650);
    QTest::qWait(150);
    auto buttons = large.findChild<QWidget *>("nowPlayingActions");
    for (auto b : buttons->findChildren<QPushButton *>())
      if (b->isVisible())
        QVERIFY(buttons->rect().contains(b->geometry()));
    QVERIFY(large.grab().save(evidence + "/now-playing-large-text.png"));
    visit(large, "Albums");
    QCOMPARE(large.trackTable()->model()->rowCount(), 3);
    QTest::qWait(150);
    auto libraryButtons = large.findChild<QWidget *>("libraryQueueActions");
    for (auto button : libraryButtons->findChildren<QPushButton *>())
      if (button->isVisible())
        QVERIFY(libraryButtons->rect().contains(button->geometry()));
    QVERIFY(large.trackTable()->height() >= 180);
    for (auto child :
         {static_cast<QWidget *>(large.trackTable()), libraryButtons}) {
      auto bounds = child->rect();
      for (auto parent = child->parentWidget(); parent && parent != &large;
           parent = parent->parentWidget()) {
        auto within =
            QRect(child->mapTo(parent, bounds.topLeft()), bounds.size());
        QVERIFY2(parent->rect().contains(within),
                 "Enlarged controls are clipped by an ancestor");
      }
    }
    QVERIFY(large.grab().save(evidence + "/now-playing-albums-large-text.png"));
    large.close();
  }
  void unavailableQueueAndLegacySession() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    Decoder d(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
              "/native.flac");
    auto good = d.metadata();
    good.title = "Available";
    auto bad = good;
    bad.path = "/fictional/unavailable.flac";
    bad.identity = {};
    bad.title = "Unavailable";
    auto ids = db.import({bad, good}, false);
    MainWindow w(db, true);
    w.show();
    w.findChild<QPushButton *>("addAllNowPlaying")->click();
    renderUntil(w, [&] { return !w.engine().playing(); });
    visit(w, "Now Playing");
    QCOMPARE(w.trackTable()->model()->rowCount(), 0);
    QCOMPARE(db.track(ids[1]).plays, 1);
    QCOMPARE(db.track(ids[0]).plays, 0);
    visit(w, "Music");
    w.trackTable()->selectRow(0);
    w.playSelection();
    renderUntil(w, [&] { return !w.engine().playing(); });
    visit(w, "Now Playing");
    QCOMPARE(w.trackTable()->model()->rowCount(), 0);
    auto tail = db.createPlaylist("Unavailable tail", {ids[1], ids[0]});
    w.refresh();
    auto session = db.setting("automaticSession");
    db.setSetting("historyPaused", true);
    visit(w, "Playlist", tail);
    w.findChild<QPushButton *>("addAllNowPlaying")->click();
    renderUntil(w, [&] { return !w.engine().playing(); });
    visit(w, "Now Playing");
    QCOMPARE(w.trackTable()->model()->rowCount(), 0);
    QCOMPARE(db.track(ids[1]).plays, 1);
    QCOMPARE(db.setting("automaticSession"), session);
    w.close();
    db.setSetting("historyPaused", false);
    Queue old;
    old.replace(db.tracks({ids[1], ids[1]}));
    old.start(1);
    old.repeat = Repeat::All;
    auto saved = old.save(1.1);
    saved["visit"] = "legacy-resume";
    db.setSetting("automaticSession", saved);
    MainWindow legacy(db, true);
    legacy.show();
    QVERIFY(!legacy.engine().playing());
    QVERIFY(legacy.engine().position() >= 1.1);
    QVERIFY(legacy.findChild<QLabel *>("playbackSource")
                ->text()
                .contains("Previous session"));
    visit(legacy, "Now Playing");
    QCOMPARE(legacy.trackTable()->model()->rowCount(), 0);
    legacy.close();
    QCOMPARE(db.setting("automaticSession")
                 .toObject()["direct"]
                 .toObject()["entries"]
                 .toArray()
                 .size(),
             2);
  }

  void bulkQueuePersistence() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    Decoder d(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
              "/native.flac");
    auto id = db.import({d.metadata()}).first();
    QVector<Id> many(100000, id);
    auto list = db.createPlaylist("Large Repeated List", many);
    MainWindow w(db, true);
    w.show();
    visit(w, "Playlist", list);
    QCOMPARE(w.trackTable()->model()->rowCount(), 100000);
    w.trackTable()->selectRow(50000);
    QElapsedTimer timer;
    timer.start();
    w.findChild<QPushButton *>("addAllNowPlaying")->click();
    w.findChild<QAction *>("Play / Pause")->trigger();
    QVERIFY(!w.engine().playing());
    visit(w, "Now Playing");
    QCOMPARE(w.trackTable()->model()->rowCount(), 100000);
    QVERIFY(w.trackTable()->model()->index(0, 0).data(Qt::UserRole + 1) !=
            w.trackTable()->model()->index(99999, 0).data(Qt::UserRole + 1));
    w.close();
    auto addMs = timer.elapsed();
    MainWindow reopened(db, true);
    reopened.show();
    QCOMPARE(reopened.trackTable()->model()->rowCount(), 100000);
    QVERIFY(!reopened.engine().playing());
    auto table = reopened.trackTable();
    table->selectRow(99999);
    reopened.findChild<QPushButton *>("removeNowPlaying")->click();
    QCOMPARE(table->model()->rowCount(), 99999);
    reopened.findChild<QPushButton *>("undoNowPlaying")->click();
    QCOMPARE(table->model()->rowCount(), 100000);
    reopened.findChild<QPushButton *>("clearNowPlaying")->click();
    reopened.close();
    QCOMPARE(
        db.sql("SELECT count(*) FROM settings WHERE key LIKE 'largeValue/%'")
            [0][0]
                .toInt(),
        0);
    QFile file(qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
               "/bulk-queue.json");
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(
        QJsonDocument(QJsonObject{{"occurrences", 100000},
                                  {"addPauseNavigateSaveMs", addMs},
                                  {"allRowsDespiteSingleSelection", true},
                                  {"restoredPaused", true},
                                  {"removeUndoClear", true}})
            .toJson());
  }
  void oneTimePrivacy() {
    QTemporaryDir temp;
    QString profile = QFileInfo(temp.path()).canonicalFilePath();
    {
      Library db(profile);
      MainWindow window(db, true);
      window.openOnce(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
          "/opus.opus");
      QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
      std::array<float, 8192> b;
      window.engine().render(b.data(), 4096);
      QTest::qWait(100);
      window.close();
      QCOMPARE(db.select().size(), 0);
      QCOMPARE(db.history().size(), 0);
      QVERIFY(!QJsonDocument(db.setting("automaticSession").toObject())
                   .toJson()
                   .contains("opus.opus"));
    }
    Library reopened(profile, false);
    QCOMPARE(reopened.select().size(), 0);
    QCOMPARE(reopened.history().size(), 0);
  }
  void historyResumePauseAndTimer() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    Decoder decoder(qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                    "/native.flac");
    auto ids = db.import({decoder.metadata()});
    auto renderTo = [&](MainWindow &window, double position) {
      QElapsedTimer timer;
      timer.start();
      std::array<float, 2048> samples;
      while (window.engine().position() < position && timer.elapsed() < 5000) {
        if (window.engine().bufferedFrames() >= 1024 ||
            window.engine().decodingFinished())
          window.engine().render(samples.data(), 1024);
        QCoreApplication::processEvents();
        QTest::qWait(1);
      }
    };
    {
      MainWindow window(db, true);
      window.show();
      window.trackTable()->selectRow(0);
      window.playSelection();
      renderTo(window, 1.8);
      window.close();
      QCOMPARE(db.track(ids[0]).plays, 1);
    }
    auto visit = db.history()[0]["visit"].toString();
    {
      MainWindow window(db, true);
      window.show();
      QVERIFY(!window.engine().playing());
      QVERIFY(window.engine().position() > 1.7);
      window.findChild<QAction *>("Play / Pause")->trigger();
      renderTo(window, 2.9);
      window.close();
      QCOMPARE(db.track(ids[0]).plays, 1);
      QCOMPARE(db.history().size(), 1);
      QCOMPARE(db.history()[0]["visit"].toString(), visit);
    }
    {
      MainWindow window(db, true);
      window.show();
      auto before = db.track(ids[0]);
      auto session = db.setting("automaticSession");
      window.findChild<QAction *>("Pause History")->trigger();
      window.trackTable()->selectRow(0);
      window.playSelection();
      renderTo(window, 2.9);
      window.close();
      QCOMPARE(db.track(ids[0]).plays, before.plays);
      QCOMPARE(db.track(ids[0]).position, before.position);
      QCOMPARE(db.track(ids[0]).listened, before.listened);
      QCOMPARE(db.setting("automaticSession"), session);
    }
    db.setSetting("historyPaused", false);
    {
      MainWindow window(db, true);
      window.show();
      window.trackTable()->selectRow(0);
      window.playSelection();
      for (auto combo : window.findChildren<QComboBox *>())
        if (combo->accessibleName() == "Repeat mode")
          combo->setCurrentIndex(2);
      window.findChild<QAction *>("Stop After This Track")->trigger();
      renderTo(window, 2.99);
      QTest::qWait(100);
      QVERIFY(!window.engine().playing());
      QCOMPARE(window.engine().currentItem(), -1);
      window.close();
    }
  }
  void aboutAndPlaylistKeyboard() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    for (auto file : {"mp3-vbr.mp3", "vorbis.ogg", "opus.opus"}) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          file);
      tracks << decoder.metadata();
    }
    auto ids = db.import(tracks);
    auto list = db.createPlaylist("Keyboard Order", ids);
    MainWindow window(db, true);
    window.show();
    QTreeWidget *sidebar = nullptr;
    for (auto tree : window.findChildren<QTreeWidget *>())
      if (tree->accessibleName() == "Library sidebar")
        sidebar = tree;
    QVERIFY(sidebar);
    auto items = sidebar->findItems("Keyboard Order",
                                    Qt::MatchExactly | Qt::MatchRecursive);
    QCOMPARE(items.size(), 1);
    sidebar->setCurrentItem(items[0]);
    sidebar->setFocus();
    QTest::keyClick(sidebar, Qt::Key_Return);
    QCoreApplication::processEvents();
    QCOMPARE(window.trackTable()->model()->rowCount(), 3);
    window.trackTable()->setFocus();
    window.trackTable()->selectRow(1);
    window.findChild<QAction *>("Move Playlist Entry Up")->trigger();
    QCOMPARE(db.playlist(list).tracks, QVector<Id>({ids[1], ids[0], ids[2]}));
    window.findChild<QAction *>("Undo")->trigger();
    QCOMPARE(db.playlist(list).tracks, ids);
    window.trackTable()->selectRow(0);
    window.playSelection();
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
    bool observed = false;
    QTimer::singleShot(50, [&] {
      auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (box) {
        auto text = box->text();
        observed = text.contains("JapaneseChess.net") &&
                   text.contains("Vacantide.com") &&
                   text.contains("technical support") &&
                   text.contains("open source") && !text.contains("<a");
        std::array<float, 2048> pcm;
        window.engine().render(pcm.data(), 1024);
        box->accept();
      }
    });
    window.showAbout();
    QVERIFY(observed);
    QVERIFY(window.engine().playing());
    QVERIFY(window.engine().position() > 0);
    window.close();
  }
  void scanReviewAndIntegrity() {
    QTemporaryDir temp;
    QString root = QFileInfo(temp.path()).canonicalFilePath(),
            music = root + "/read-only-music", album = music + "/Album",
            disc = album + "/Disc 1";
    QVERIFY(QDir().mkpath(disc));
    QMap<QString, QByteArray> hashes;
    for (auto name :
         {"mp3-cbr.mp3", "vorbis.ogg", "opus.opus", "truncated.ogg"}) {
      QString path = (QString(name) == "opus.opus" ? disc : music) + "/" + name;
      QVERIFY(QFile::copy(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
              name,
          path));
      QFile f(path);
      QVERIFY(f.open(QIODevice::ReadOnly));
      hashes[path] =
          QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
      f.close();
      QVERIFY(f.setPermissions(QFile::ReadOwner));
    }
    QFile::setPermissions(music, QFile::ReadOwner | QFile::ExeOwner);
    QFile::setPermissions(album, QFile::ReadOwner | QFile::ExeOwner);
    QFile::setPermissions(disc, QFile::ReadOwner | QFile::ExeOwner);
    Library db(root + "/profile");
    MainWindow window(db, true);
    window.show();
    QTimer approvals;
    approvals.setInterval(20);
    int stages = 0;
    bool recursiveDefault = false, scanOnlyRoot = false;
    int reviewedEntries = 0;
    bool filterFound = false, selectionPreserved = false, liveCounts = false;
    QVector<int> filteredRowCounts, existingRowCounts;
    connect(&approvals, &QTimer::timeout, &window, [&] {
      auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!dialog)
        return;
      if (dialog->windowTitle() == "Scan Selected Folders") {
        auto table = dialog->findChild<QTableWidget *>();
        if (table && table->rowCount() == 1) {
          recursiveDefault = table->item(0, 1)->checkState() == Qt::Checked;
          if (scanOnlyRoot)
            table->item(0, 1)->setCheckState(Qt::Unchecked);
          stages |= 1;
          dialog->accept();
        }
      } else if (dialog->windowTitle() == "Review Scan Results") {
        auto table = dialog->findChild<QTableWidget *>("scanReviewTable");
        auto filter = dialog->findChild<QComboBox *>("scanReviewFilter");
        auto counts = dialog->findChild<QLabel *>("scanReviewCounts");
        reviewedEntries = table ? table->rowCount() : -1;
        filterFound = table && filter && counts;
        if (filterFound) {
          auto visible = [&] {
            int count = 0;
            for (int row = 0; row < table->rowCount(); ++row)
              count += !table->isRowHidden(row);
            return count;
          };
          if (scanOnlyRoot) {
            filter->setCurrentIndex(2);
            existingRowCounts << visible();
            filter->setCurrentIndex(1);
            existingRowCounts << visible();
          } else {
            QVector<Qt::CheckState> before;
            int editable = -1;
            for (int row = 0; row < table->rowCount(); ++row) {
              before << table->item(row, 0)->checkState();
              if (before.last() == Qt::Checked)
                editable = row;
            }
            filteredRowCounts << visible();
            if (editable >= 0) {
              auto check = table->item(editable, 0);
              check->setCheckState(Qt::Unchecked);
              filter->setCurrentIndex(2);
              filteredRowCounts << visible();
              liveCounts = counts->text().contains("Showing 2 of 4") &&
                           counts->text().contains("2 not selected");
              dialog->grab().save(
                  qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
                  "/scan-not-selected.png");
              check->setCheckState(Qt::Checked);
              filteredRowCounts << visible();
              filter->setCurrentIndex(1);
              filteredRowCounts << visible();
              check->setCheckState(Qt::Unchecked);
              filteredRowCounts << visible();
              filter->setCurrentIndex(0);
              filteredRowCounts << visible();
              check->setCheckState(Qt::Checked);
              filter->setCurrentIndex(2);
              filteredRowCounts << visible();
              selectionPreserved = true;
              for (int row = 0; row < table->rowCount(); ++row)
                selectionPreserved &=
                    table->item(row, 0)->checkState() == before[row];
              // All approved rows are hidden when Add Selected is accepted.
            }
          }
        }
        stages |= 2;
        if (scanOnlyRoot)
          dialog->reject();
        else
          dialog->accept();
      }
    });
    approvals.start();
    window.scanFolder(music);
    approvals.stop();
    QCOMPARE(stages, 3);
    QVERIFY(recursiveDefault);
    QCOMPARE(reviewedEntries, 4);
    QVERIFY(filterFound);
    QVERIFY(selectionPreserved);
    QVERIFY(liveCounts);
    QCOMPARE(filteredRowCounts, QVector<int>({4, 2, 1, 3, 2, 4, 1}));
    QCOMPARE(db.select().size(), 3);
    // The listener can still restrict an individual root to its direct files.
    scanOnlyRoot = true;
    stages = 0;
    approvals.start();
    window.scanFolder(music);
    approvals.stop();
    QCOMPARE(stages, 3);
    QVERIFY(recursiveDefault);
    QCOMPARE(reviewedEntries, 3);
    QCOMPARE(existingRowCounts, QVector<int>({3, 0}));
    QCOMPARE(db.select().size(), 3);
    auto ids = db.select();
    auto t = db.track(ids[0]);
    t.favorite = true;
    t.rating = 4;
    db.update(t);
    auto list = db.createPlaylist("Read-only source", {ids[0], ids[1], ids[0]});
    auto edited = db.playlist(list);
    std::reverse(edited.tracks.begin(), edited.tracks.end());
    db.editPlaylist(edited);
    db.undo();
    window.trackTable()->selectRow(0);
    window.playSelection();
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 2048, 5000);
    std::array<float, 2048> samples;
    window.engine().render(samples.data(), 1024);
    window.findChild<QAction *>("Ambient Visualizer")->trigger();
    QTest::qWait(150);
    for (auto visual : window.findChildren<Visualizer *>())
      visual->close();
    db.removeTracks({ids[0]});
    db.undo();
    db.backup(root + "/private-copy.gene-backup");
    window.close();
    QCOMPARE(QDir(music).entryList(QDir::Files).size(), 3);
    QCOMPARE(QDir(disc).entryList(QDir::Files), QStringList{"opus.opus"});
    QCOMPARE(QDir(music).entryList(QDir::Dirs | QDir::NoDotAndDotDot),
             QStringList{"Album"});
    QCOMPARE(QDir(album).entryList(QDir::Dirs | QDir::NoDotAndDotDot),
             QStringList{"Disc 1"});
    for (auto it = hashes.begin(); it != hashes.end(); ++it) {
      QFile file(it.key());
      QVERIFY(file.open(QIODevice::ReadOnly));
      QCOMPARE(
          QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256),
          it.value());
      file.close();
      file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    QFile::setPermissions(music, QFile::ReadOwner | QFile::WriteOwner |
                                     QFile::ExeOwner);
    QFile::setPermissions(album, QFile::ReadOwner | QFile::WriteOwner |
                                     QFile::ExeOwner);
    QFile::setPermissions(disc, QFile::ReadOwner | QFile::WriteOwner |
                                    QFile::ExeOwner);
  }
  void mixedSessionSoak() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    QVector<Track> tracks;
    for (auto name : {"mp3-vbr.mp3", "vorbis.ogg", "opus.opus", "native.flac",
                      "aac.m4a", "hires-alac.m4a"}) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          name);
      tracks << decoder.metadata();
    }
    auto ids = db.import(tracks);
    auto list = db.createPlaylist("Soak", ids);
    db.setSetting("normalization", 0);
    MainWindow window(db, true);
    window.show();
    window.trackTable()->selectAll();
    window.playSelection();
    Visualizer visual(window.engine(), true);
    visual.setAttribute(Qt::WA_DeleteOnClose, false);
    visual.showFullScreen();
    int seconds = qEnvironmentVariableIntValue("GENE_SOAK_SECONDS");
    if (seconds <= 0)
      seconds = 5;
    struct rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    auto initial = usage.ru_maxrss;
    QElapsedTimer timer;
    timer.start();
    int steps = 0;
    quint64 frames = 0;
    while (timer.elapsed() < seconds * 1000) {
      QCoreApplication::processEvents();
      if (steps % 20 == 0) {
        window.searchField()->setText(steps % 40 ? "Café" : "");
        auto p = db.playlist(list);
        std::reverse(p.tracks.begin(), p.tracks.end());
        db.editPlaylist(p);
      }
      if (steps % 25 == 0) {
        window.findChild<QAction *>("Next")->trigger();
        if (!window.engine().playing())
          window.findChild<QAction *>("Play / Pause")->trigger();
      }
      if (steps % 13 == 0)
        window.engine().seek(.3 + (steps % 3) * .5);
      QTest::qWait(5);
      size_t count = std::min<size_t>(2048, window.engine().bufferedFrames());
      if (count) {
        std::array<float, 4096> block{};
        window.engine().render(block.data(), count);
        for (size_t i = 0; i < count * 2; ++i)
          QVERIFY(std::isfinite(block[i]));
        frames += count;
      }
      ++steps;
    }
    visual.close();
    window.close();
    getrusage(RUSAGE_SELF, &usage);
    QJsonObject report{
        {"seconds", seconds},
        {"iterations", steps},
        {"frames", qint64(frames)},
        {"underruns", qint64(window.engine().underruns())},
        {"initialMaxRss", qint64(initial)},
        {"finalMaxRss", qint64(usage.ru_maxrss)},
        {"rssUnits", QSysInfo::kernelType() == "darwin" ? "bytes" : "KiB"},
        {"visual", "full-screen Ambient"},
        {"sink", "deterministic production callback"}};
    QFile output(qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
                 "/soak.json");
    QVERIFY(output.open(QIODevice::WriteOnly));
    output.write(QJsonDocument(report).toJson());
    QVERIFY(frames > 48000);
    QVERIFY(window.engine().takeError().isEmpty());
  }
  void filterBenchmark() {
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    QVector<Track> data;
    data.reserve(100000);
    for (int i = 0; i < 100000; ++i) {
      Track t;
      t.path = QString("/fictional-library/folder-%1/track-%2.flac")
                   .arg(i % 50)
                   .arg(i);
      t.title =
          QString("Track %1 %2").arg(i).arg(i % 7 == 0 ? "Café" : "Morning");
      t.artist = QString("Artist %1").arg(i % 500);
      t.album = QString("Release %1").arg(i / 12);
      t.albumArtist = t.artist;
      t.genre = i % 2 ? "Jazz" : "Ambient";
      t.year = 1950 + i % 75;
      t.duration = 180 + i % 120;
      t.releaseKey = t.album;
      t.tags = i % 11 == 0 ? "instrumental" : "";
      if (i < 3)
        t.path = qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) +
                 "/" + QStringList{"mp3-vbr.mp3", "vorbis.ogg", "opus.opus"}[i];
      data << t;
    }
    db.import(data, false);
    data.clear();
    MainWindow window(db, true);
    window.show();
    QTest::qWait(300);
    window.trackTable()->selectionModel()->select(
        QItemSelection(window.trackTable()->model()->index(0, 0),
                       window.trackTable()->model()->index(2, 0)),
        QItemSelectionModel::Select | QItemSelectionModel::Rows);
    window.playSelection();
    QStringList queries = {"1223",
                           "artist:\"Artist 12\"",
                           "album:\"Release 789\"",
                           "cafe year:1960-1969",
                           "tags:instrumental",
                           "Morning -cafe"};
    QVector<double> times;
    QJsonArray trials;
    for (int trial = 0; trial < 30; ++trial) {
      if (trial % 5 == 0)
        window.findChild<QAction *>("Next")->trigger();
      if (!window.engine().playing())
        window.findChild<QAction *>("Play / Pause")->trigger();
      QTest::qWait(5);
      std::array<float, 1024> block{};
      window.engine().render(block.data(), 512);
      auto query = queries[trial % queries.size()];
      QSignalSpy reset(window.trackTable()->model(),
                       &QAbstractItemModel::modelReset);
      window.searchField()->selectAll();
      QElapsedTimer elapsed;
      elapsed.start();
      QTest::keyClicks(window.searchField(), query);
      QCoreApplication::processEvents();
      QVERIFY(!reset.isEmpty());
      window.trackTable()->viewport()->repaint();
      double ms = elapsed.nsecsElapsed() / 1e6;
      times << ms;
      trials << QJsonObject{
          {"query", query},
          {"milliseconds", ms},
          {"visibleRows", window.trackTable()->model()->rowCount()}};
      QCoreApplication::processEvents();
    }
    std::sort(times.begin(), times.end());
    double median = times[times.size() / 2],
           p95 = times[int(std::ceil(times.size() * .95)) - 1];
    QJsonObject report{
        {"tracks", 100000},
        {"concurrentQueueControls",
         "Next, Play/Pause and production PCM callback"},
        {"trials", trials},
        {"medianMs", median},
        {"p95Ms", p95},
        {"platform", QSysInfo::prettyProductName()},
        {"architecture", QSysInfo::currentCpuArchitecture()},
        {"build", "Release"},
        {"Qt", QT_VERSION_STR},
        {"measurement", "QTest key events through table viewport repaint"}};
    QFile file(qEnvironmentVariable("GENE_EVIDENCE_DIR", GENE_EVIDENCE_DIR) +
               "/filter-benchmark.json");
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(report).toJson());
    file.close();
    QVERIFY2(
        p95 <= 100,
        qPrintable(
            QString("Input-to-visible p95 %1 ms exceeds 100 ms").arg(p95)));
    window.close();
  }
};
QTEST_MAIN(UiTests)
#include "test_ui.moc"
