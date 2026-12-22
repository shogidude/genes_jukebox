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
    chooseGroup("zulu");
    navigate("Up Next");
    QVERIFY(window.findChild<QDockWidget *>("queueDock")->isVisible());
    QCOMPARE(sidebar->currentItem()->text(0), "Artists");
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
    QTest::keyClick(window.trackTable(), Qt::Key_Return);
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
    QVERIFY(!window.engine().playing());
    QVERIFY(window.engine().decodingFinished());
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
    QTest::newRow("sorted-filtered-album") << false << 1 << false;
    QTest::newRow("repeated-playlist-occurrence") << true << 1 << false;
    QTest::newRow("multiple-selected-tracks") << false << 2 << false;
    QTest::newRow("whole-view-without-selection") << false << 0 << false;
    QTest::newRow("chosen-track-before-shuffle") << false << 1 << true;
  }
  void playFromDisplayedTrack() {
    QFETCH(bool, playlist);
    QFETCH(int, selectionCount);
    QFETCH(bool, shuffled);
    QTemporaryDir temp;
    Library db(QFileInfo(temp.path()).canonicalFilePath());
    db.setSetting("normalization", 0);
    QVector<Track> tracks;
    QStringList titles{"Coda", "Arrival", "Bridge", "Another Record"};
    for (auto file :
         {"mp3-vbr.mp3", "vorbis.ogg", "opus.opus", "native.flac"}) {
      Decoder decoder(
          qEnvironmentVariable("GENE_FIXTURE_DIR", GENE_FIXTURE_DIR) + "/" +
          file);
      auto t = decoder.metadata();
      t.title = titles[tracks.size()];
      t.artist.clear();
      t.album = tracks.size() < 3 ? "Fixture Album" : "Other Album";
      tracks << t;
    }
    auto ids = db.import(tracks);
    QVector<Id> displayed{ids[1], ids[2], ids[0]};
    if (playlist) {
      displayed = {ids[0], ids[1], ids[0], ids[2]};
      db.createPlaylist("Repeated Entries", displayed);
    }
    MainWindow window(db, true);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QTreeWidget *sidebar = nullptr;
    QListWidget *albumFilter = nullptr, *upNext = nullptr;
    QComboBox *shuffleMode = nullptr;
    for (auto tree : window.findChildren<QTreeWidget *>())
      if (tree->accessibleName() == "Library sidebar")
        sidebar = tree;
    for (auto list : window.findChildren<QListWidget *>()) {
      if (list->accessibleName() == "Album filter")
        albumFilter = list;
      if (list->accessibleName() == "Queue occurrences")
        upNext = list;
    }
    for (auto combo : window.findChildren<QComboBox *>())
      if (combo->accessibleName() == "Shuffle mode")
        shuffleMode = combo;
    QVERIFY(sidebar && albumFilter && upNext && shuffleMode);
    auto items = sidebar->findItems(playlist ? "Repeated Entries" : "Albums",
                                    Qt::MatchExactly | Qt::MatchRecursive);
    QCOMPARE(items.size(), 1);
    sidebar->setCurrentItem(items[0]);
    sidebar->setFocus();
    QTest::keyClick(sidebar, Qt::Key_Return);
    auto table = window.trackTable();
    if (!playlist) {
      auto albums = albumFilter->findItems("Fixture Album", Qt::MatchExactly);
      QCOMPARE(albums.size(), 1);
      albumFilter->setCurrentItem(albums[0]);
      QTRY_COMPARE(table->model()->rowCount(), 3);
      auto header = table->horizontalHeader();
      QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                        QPoint(header->sectionViewportPosition(0) + 20,
                               header->height() / 2));
    }
    QCOMPARE(table->model()->rowCount(), displayed.size());
    for (int row = 0; row < displayed.size(); ++row)
      QCOMPARE(table->model()->index(row, 0).data(Qt::UserRole).toLongLong(),
               displayed[row]);
    int startRow = selectionCount == 1 ? (playlist ? 2 : 1) : 0;
    table->clearSelection();
    if (selectionCount == 1)
      table->selectRow(startRow);
    else if (selectionCount == 2) {
      QItemSelection selected;
      for (int row : {0, 2})
        selected.select(table->model()->index(row, 0),
                        table->model()->index(row, 0));
      table->selectionModel()->select(selected, QItemSelectionModel::Select |
                                                    QItemSelectionModel::Rows);
    }
    if (shuffled)
      shuffleMode->setCurrentIndex(int(Shuffle::Once));
    table->setFocus();
    QTest::keyClick(table, Qt::Key_Return);
    QVector<Id> queued = selectionCount == 2
                             ? QVector<Id>{displayed[0], displayed[2]}
                             : displayed;
    QCOMPARE(upNext->count(), queued.size());
    QCOMPARE(upNext->item(startRow)->text(),
             "▶  " + db.track(queued[startRow]).title);
    auto now = window.findChild<QLabel *>("nowPlaying");
    QVERIFY(now);
    QTRY_COMPARE(now->text(), db.track(queued[startRow]).title);
    QTRY_VERIFY_WITH_TIMEOUT(window.engine().bufferedFrames() > 4096, 5000);
    QVector<Id> heard;
    int count = shuffled ? queued.size() : queued.size() - startRow;
    std::array<float, 2048> samples;
    for (int item = 0; item < count; ++item) {
      QCOMPARE(window.engine().currentItem(), item);
      QVERIFY(window.engine().playing());
      QTest::qWait(
          100); // Let the production UI observe the rendered transition.
      int current = -1;
      for (int row = 0; row < upNext->count(); ++row)
        if (upNext->item(row)->text().startsWith("▶  "))
          current = row;
      QVERIFY(current >= 0);
      if (!shuffled)
        QCOMPARE(current, startRow + item);
      heard << queued[current];
      QCOMPARE(now->text(), db.track(heard.last()).title);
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
               "Playback did not reach the next boundary");
    }
    QVERIFY(!window.engine().playing());
    QVERIFY(window.engine().decodingFinished());
    QCOMPARE(window.engine().bufferedFrames(), 0);
    QCOMPARE(window.engine().currentItem(), count - 1);
    if (shuffled) {
      QCOMPARE(heard.first(), queued[startRow]);
      QCOMPARE(QSet<Id>(heard.begin(), heard.end()),
               QSet<Id>(queued.begin(), queued.end()));
    } else
      QCOMPARE(heard, queued.mid(startRow));
    window.close();
    for (auto id : ids)
      QCOMPARE(db.track(id).plays, heard.count(id));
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
      QCOMPARE(window.engine().currentItem(), 0);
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
