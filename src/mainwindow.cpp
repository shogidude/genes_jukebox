// SPDX-License-Identifier: Apache-2.0
#include "mainwindow.h"
#include "cdripdialog.h"
#include "coverdialog.h"
#include "rules.h"
#include "visualizer.h"
#include <QtConcurrent>
#include <cmath>
namespace gene {
namespace {
const QString albumBrowseGroup =
    "json_array(gene_fold(coalesce(json_extract(data,'$.album'),'')),"
    "gene_fold(coalesce(json_extract(data,'$.edition'),'')),"
    "CASE WHEN trim(coalesce(json_extract(data,'$.album'),''))='' "
    "THEN release_key ELSE '' END)";
}
MainWindow::MainWindow(Library &d, bool test, CoverHttp::Transport transport)
    : db(d), audio(test), coverTransport(std::move(transport)) {
  setObjectName("GeneMainWindow");
  setWindowTitle("Gene’s Jukebox");
  resize(1280, 800);
  setMinimumSize(780, 500);
  setAcceptDrops(true);
  dsp =
      DspSettings::fromJson(db.setting("dsp", DspSettings().json()).toObject());
  normalization = db.setting("normalization", 1).toInt();
  fade = db.setting("crossfade", 0).toDouble();
  buildUi();
  menus();
  applyTheme();
  view = db.setting("startup", "Music").toString();
  if (view == "Last local session") {
    view = db.setting("lastView", "Music").toString();
    playlistId = db.setting("lastPlaylist", 0).toInteger();
    collection = db.setting("lastCollection").toString();
    browseValue = db.setting("lastBrowseValue").toString();
    browseFiltered = db.setting("lastBrowseFiltered", false).toBool();
    if (view == "Folder")
      folder->setText(db.setting("lastFolder").toString());
    if (playlistId) {
      try {
        db.playlist(playlistId);
      } catch (...) {
        playlistId = 0;
        view = "Music";
      }
    }
  }
  if (QStringList{"History", "Up Next", "Playlists", "Smart Playlists"}
          .contains(view))
    view = "Music";
  refreshSidebar();
  refreshBrowseGroups();
  facets();
  restoreLayout();
  auto state = db.setting("windowState").toString();
  if (!state.isEmpty())
    restoreState(QByteArray::fromBase64(state.toLatin1()));
  filter();
  updateAudioSettings();
  refreshAnalysisLevels();
  auto savedDevice = db.setting("deviceName").toString();
  if (!savedDevice.isEmpty()) {
    auto available = audio.devices();
    int index = available.indexOf(savedDevice);
    if (index >= 0 && available.count(savedDevice) == 1) {
      try {
        audio.chooseDevice(index);
      } catch (const std::exception &) {
        audio.requireDeviceSelection();
      }
    } else {
      audio.requireDeviceSelection();
      status->setText("Saved output is unavailable. Choose an output in "
                      "Preferences before playing.");
    }
  }
  analysisPool.setMaxThreadCount(1);
  analysisPool.setThreadPriority(QThread::LowestPriority);
  connect(&analysisWatcher, &QFutureWatcherBase::finished, this, [this] {
    if (closing)
      return;
    guarded([&] {
      QStringList measuredReleases;
      for (const auto &result : analysisWatcher.result()) {
        if (result.id <= 0 || db.readOnly()) {
          if (result.loudness && result.peak)
            audio.measured(result);
          continue;
        }
        auto current = db.track(result.id);
        if (current.identity != result.identity)
          continue;
        current.loudness = result.loudness;
        current.peak = result.peak;
        db.update(current, false);
        if (!measuredReleases.contains(current.releaseKey))
          measuredReleases << current.releaseKey;
        if (current.loudness && current.peak)
          audio.measured(current);
      }
      if (!measuredReleases.isEmpty())
        refreshAnalysisLevels(measuredReleases);
      status->setText(
          pendingAnalysis.isEmpty()
              ? "Loudness analysis finished; current-track gain stays constant."
              : QString("Loudness analysis: %1 files remaining")
                    .arg(pendingAnalysis.size()));
      runAnalysis();
    });
  });
  auto session = db.setting("automaticSession").toObject();
  if (!session.isEmpty()) {
    try {
      queue.restore(session, db);
      restoredPosition = session["position"].toDouble();
      if (queue.current >= 0)
        rebuildPlan(false, restoredPosition);
      if (session.contains("visit") && !plan.isEmpty())
        visits[0] = session["visit"].toString();
      refreshQueue();
    } catch (const std::exception &e) {
      status->setText(e.what());
    }
  }
  connect(&tickTimer, &QTimer::timeout, this, &MainWindow::tick);
  tickTimer.start(50);
  facetTimer.setSingleShot(true);
  connect(&facetTimer, &QTimer::timeout, this, [this] { facets(); });
  updateCover();
  if (!db.readOnly() &&
      !db.sql("SELECT 1 FROM cover_jobs WHERE slot=2 LIMIT 1").isEmpty())
    backgroundCovers(); // Restore saved status, never start network requests.
}
MainWindow::~MainWindow() {
  closing = true;
  resetCoverDownloads();
  analysisCancel = true;
  pendingAnalysis.clear();
  analysisWatcher.waitForFinished();
  if (visual) {
    disconnect(visual, nullptr, this, nullptr);
    delete visual;
  }
  if (mini)
    mini->close();
  audio.pause();
}
void MainWindow::guarded(const std::function<void()> &f) {
  try {
    f();
  } catch (const std::exception &e) {
    QMessageBox::warning(this, "Gene’s Jukebox", QString::fromUtf8(e.what()));
  }
}
QAction *MainWindow::action(QMenu *m, QString name, QString shortcut,
                            const std::function<void()> &fn) {
  auto *a = m->addAction(name);
  a->setObjectName(name);
  auto saved = db.setting("shortcut/" + name, shortcut).toString();
  if (!saved.isEmpty())
    a->setShortcut(QKeySequence(saved));
  connect(a, &QAction::triggered, this, [this, fn] { guarded(fn); });
  actions[name] = a;
  return a;
}
void MainWindow::buildUi() {
  auto *central = new QWidget;
  auto *layout = new QVBoxLayout(central);
  layout->setContentsMargins(12, 10, 12, 8);
  layout->setSpacing(8);
  setCentralWidget(central);
  auto *top = new QHBoxLayout;
  layout->addLayout(top);
  auto *prev = new QPushButton("◀◀");
  prev->setAccessibleName("Previous track");
  playButton = new QPushButton("Play");
  playButton->setAccessibleName("Play or pause");
  auto *nextButton = new QPushButton("▶▶");
  nextButton->setAccessibleName("Next track");
  for (auto b : {prev, playButton, nextButton}) {
    b->setMinimumHeight(34);
    top->addWidget(b);
  }
  connect(prev, &QPushButton::clicked, this,
          [this] { guarded([&] { previous(); }); });
  connect(playButton, &QPushButton::clicked, this,
          [this] { guarded([&] { togglePlay(); }); });
  connect(nextButton, &QPushButton::clicked, this,
          [this] { guarded([&] { next(); }); });
  auto *playing = new QVBoxLayout;
  top->addLayout(playing, 1);
  now = new QLabel("Your collection. Your way.");
  now->setObjectName("nowPlaying");
  now->setTextInteractionFlags(Qt::TextSelectableByMouse);
  playing->addWidget(now);
  auto *timeline = new QHBoxLayout;
  playing->addLayout(timeline);
  clock = new QLabel("0:00 / 0:00");
  timeline->addWidget(clock);
  seek = new QSlider(Qt::Horizontal);
  seek->setRange(0, 10000);
  seek->setAccessibleName("Seek within track");
  timeline->addWidget(seek, 1);
  connect(seek, &QSlider::sliderReleased, this, [this] {
    guarded([&] {
      if (audio.currentItem() >= 0 && audio.currentItem() < plan.size())
        audio.seek(plan[audio.currentItem()].track.duration * seek->value() /
                   10000.0);
    });
  });
  volume = new QSlider(Qt::Horizontal);
  volume->setRange(0, 100);
  volume->setValue(qRound(dsp.volume * 100));
  volume->setMaximumWidth(100);
  volume->setAccessibleName("Volume");
  top->addWidget(new QLabel("Volume"));
  top->addWidget(volume);
  connect(volume, &QSlider::valueChanged, this, [this](int n) {
    dsp.volume = n / 100.0;
    updateAudioSettings();
  });
  auto *controls = new QHBoxLayout;
  layout->addLayout(controls);
  shuffle = new QComboBox;
  shuffle->setAccessibleName("Shuffle mode");
  shuffle->addItems(shuffleNames());
  controls->addWidget(shuffle);
  repeat = new QComboBox;
  repeat->setAccessibleName("Repeat mode");
  repeat->addItems({"Repeat off", "Repeat one", "Repeat all"});
  controls->addWidget(repeat);
  connect(shuffle, &QComboBox::currentIndexChanged, this, [this](int n) {
    queue.setMode(Shuffle(n));
    if (queue.current >= 0)
      rebuildPlan(audio.playing(), audio.position());
    refreshQueue();
  });
  connect(repeat, &QComboBox::currentIndexChanged, this,
          [this](int n) { queue.repeat = Repeat(n); });
  controls->addStretch();
  scope = new QComboBox;
  scope->addItems({"Entire library", "Current view"});
  scope->setAccessibleName("Search scope");
  controls->addWidget(scope);
  search = new QLineEdit;
  search->setObjectName("filterLibrary");
  search->setAccessibleName("Filter Library");
  search->setPlaceholderText("Filter Library · title, artist, album, tags…");
  search->setClearButtonEnabled(true);
  search->setMinimumWidth(260);
  controls->addWidget(search, 1);
  filterTimer.setSingleShot(true);
  filterTimer.setInterval(0);
  connect(&filterTimer, &QTimer::timeout, this, [this] {
    try {
      filter();
    } catch (const std::exception &e) {
      status->setText(QString::fromUtf8(e.what()));
    }
  });
  connect(search, &QLineEdit::textChanged, this, [this] {
    if (!searching && !search->text().isEmpty()) {
      beforeSearch = selected();
      scrollBefore = table->verticalScrollBar()->value();
      searching = true;
    }
    filterTimer.start();
  });
  connect(scope, &QComboBox::currentIndexChanged, this,
          [this] { filterTimer.start(); });
  auto *split = new QSplitter;
  split->setObjectName("mainSplitter");
  layout->addWidget(split, 1);
  sidebar = new QTreeWidget;
  sidebar->setAccessibleName("Library sidebar");
  sidebar->installEventFilter(this);
  sidebar->setHeaderHidden(true);
  sidebar->setMinimumWidth(150);
  sidebar->setMaximumWidth(300);
  split->addWidget(sidebar);
  connect(sidebar, &QTreeWidget::itemActivated, this,
          [this](auto *item, int) { guarded([&] { selectView(item); }); });
  connect(sidebar, &QTreeWidget::itemClicked, this,
          [this](auto *i, int) { guarded([&] { selectView(i); }); });
  auto *right = new QWidget;
  auto *rightLayout = new QVBoxLayout(right);
  rightLayout->setContentsMargins(0, 0, 0, 0);
  split->addWidget(right);
  split->setStretchFactor(1, 1);
  auto *emptyActions = new QHBoxLayout;
  rightLayout->addLayout(emptyActions);
  auto *scan = new QPushButton("Scan Selected Folders…");
  scan->setObjectName("scanFolders");
  auto *open = new QPushButton("Open for Playback…");
  auto *newList = new QPushButton("+ Playlist");
  emptyActions->addWidget(scan);
  emptyActions->addWidget(open);
  emptyActions->addStretch();
  emptyActions->addWidget(newList);
  connect(scan, &QPushButton::clicked, this, [this] {
    guarded([&] {
      if (Dialogs::scan(this, db)) {
        refresh();
        scheduleAnalysis();
      }
    });
  });
  connect(open, &QPushButton::clicked, this, [this] {
    auto path = QFileDialog::getOpenFileName(
        this, "Open once for playback (not added to library)", {},
        "Audio files (*);;All files (*)");
    if (!path.isEmpty())
      guarded([&] { openOnce(path); });
  });
  connect(newList, &QPushButton::clicked, this,
          [this] { guarded([&] { newPlaylist(); }); });
  viewHeading = new QLabel;
  viewHeading->setObjectName("viewHeading");
  viewHeading->setWordWrap(true);
  viewHeading->setStyleSheet("font-weight: 600;");
  auto *viewControls = new QHBoxLayout;
  viewControls->addWidget(viewHeading, 1);
  splitAlbumsByArtist = new QCheckBox("Split by artist");
  splitAlbumsByArtist->setObjectName("splitAlbumsByArtist");
  splitAlbumsByArtist->setAccessibleName("Split albums by artist");
  splitAlbumsByArtist->setChecked(
      db.setting("splitAlbumsByArtist", false).toBool());
  splitAlbumsByArtist->hide();
  viewControls->addWidget(splitAlbumsByArtist);
  rightLayout->addLayout(viewControls);
  connect(splitAlbumsByArtist, &QCheckBox::toggled, this, [this](bool split) {
    guarded([&] {
      db.setSetting("splitAlbumsByArtist", split);
      if (view == "Albums") {
        if (browseFiltered && browseGroups->currentItem()) {
          if (split) {
            const auto releases = browseGroups->currentItem()
                                      ->data(0, Qt::UserRole + 1)
                                      .toStringList();
            const auto previous = db.setting("albumArtistSelection").toString();
            browseValue =
                releases.contains(previous) ? previous : releases.value(0);
          } else
            db.setSetting("albumArtistSelection", browseValue);
        }
        clearViewFilters();
        refreshBrowseGroups();
        facets();
        filter();
      }
    });
  });
  browser = new QWidget;
  auto *bl = new QVBoxLayout(browser);
  bl->setContentsMargins(0, 0, 0, 0);
  auto *columns = new QHBoxLayout;
  bl->addLayout(columns);
  auto makeFacet = [&](QString label) {
    auto *v = new QVBoxLayout;
    columns->addLayout(v);
    v->addWidget(new QLabel(label));
    auto *w = new QListWidget;
    w->setAccessibleName(label + " filter");
    w->setMaximumHeight(72);
    w->setMinimumHeight(40);
    v->addWidget(w);
    return w;
  };
  genres = makeFacet("Genre");
  artists = makeFacet("Artist");
  albums = makeFacet("Album");
  auto *extras = new QHBoxLayout;
  bl->addLayout(extras);
  year = new QLineEdit;
  year->setPlaceholderText("Year or range");
  year->setMaximumWidth(150);
  folder = new QLineEdit;
  folder->setPlaceholderText("Indexed folder path");
  extras->addWidget(year);
  extras->addWidget(folder);
  rightLayout->addWidget(browser);
  for (auto *w : {genres, artists, albums})
    connect(w, &QListWidget::currentTextChanged, this, [this] {
      if (!updating) {
        facetTimer.start(0);
        filterTimer.start();
      }
    });
  connect(year, &QLineEdit::textChanged, this, [this] { filterTimer.start(); });
  connect(folder, &QLineEdit::textChanged, this,
          [this] { filterTimer.start(); });
  year->setAccessibleName("Year filter");
  folder->setAccessibleName("Folder filter");
  auto *trackBrowser = new QSplitter;
  trackBrowser->setObjectName("trackBrowser");
  browseGroups = new QTreeWidget;
  browseGroups->setObjectName("browseGroups");
  browseGroups->setAccessibleName("Browse groups");
  browseGroups->setRootIsDecorated(false);
  browseGroups->setMinimumWidth(200);
  browseGroups->setMaximumWidth(360);
  browseGroups->setUniformRowHeights(true);
  trackBrowser->addWidget(browseGroups);
  connect(browseGroups, &QTreeWidget::currentItemChanged, this,
          [this](QTreeWidgetItem *item) {
            if (!item || updating)
              return;
            guarded([&] {
              browseFiltered = item->data(0, Qt::UserRole).isValid();
              browseValue = item->data(0, Qt::UserRole).toString();
              clearViewFilters();
              facets();
              filter();
            });
          });
  table = new QTableView;
  table->setObjectName("trackTable");
  table->setAccessibleName("Tracks");
  model = new TrackModel(db, this);
  table->setModel(model);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setAlternatingRowColors(true);
  table->setShowGrid(false);
  table->setDragEnabled(true);
  table->setAcceptDrops(true);
  table->setDropIndicatorShown(true);
  table->viewport()->installEventFilter(this);
  sidebar->setAcceptDrops(true);
  sidebar->viewport()->installEventFilter(this);
  table->horizontalHeader()->setSectionsMovable(true);
  table->horizontalHeader()->setStretchLastSection(false);
  table->verticalHeader()->setVisible(false);
  table->verticalHeader()->setDefaultSectionSize(27);
  table->setColumnWidth(0, 240);
  table->setColumnWidth(1, 65);
  table->setColumnWidth(2, 170);
  table->setColumnWidth(3, 200);
  for (int i = 10; i < model->columnCount(); ++i)
    table->hideColumn(i);
  table->setMinimumHeight(180);
  trackBrowser->addWidget(table);
  trackBrowser->setStretchFactor(1, 1);
  trackBrowser->setSizes({270, 800});
  rightLayout->addWidget(trackBrowser, 1);
  connect(table, &QTableView::doubleClicked, this,
          [this] { guarded([&] { playSelection(); }); });
  connect(table->horizontalHeader(), &QHeaderView::sectionClicked, this,
          [this](int col) {
            sortOrder = sortColumn == col && sortOrder == Qt::AscendingOrder
                            ? Qt::DescendingOrder
                            : Qt::AscendingOrder;
            sortColumn = col;
            model->sort(col, sortOrder);
            table->horizontalHeader()->setSortIndicator(col, sortOrder);
            table->horizontalHeader()->setSortIndicatorShown(true);
          });
  connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
          [this] {
            auto ids = selected();
            double duration = 0;
            if (!ids.isEmpty())
              duration = db.sql("SELECT coalesce(sum(t.duration),0) FROM "
                                "json_each(?) j JOIN tracks t ON t.id=j.value",
                                {QString::fromUtf8(
                                    QJsonDocument(idsJson(ids))
                                        .toJson(QJsonDocument::Compact))})[0][0]
                             .toDouble();
            if (!ids.isEmpty())
              status->setText(QString("%1 selected · %2")
                                  .arg(ids.size())
                                  .arg(timeText(duration)));
            updateCover();
          });
  cover = new QToolButton;
  cover->setObjectName("albumCoverButton");
  cover->setAccessibleName("Album cover actions");
  cover->setFixedSize(72, 72);
  cover->setIconSize(QSize(68, 68));
  cover->setAutoRaise(true);
  cover->setCursor(Qt::PointingHandCursor);
  cover->setIcon(QIcon(":/placeholder.png"));
  coverMenu = new QMenu(cover);
  coverMenu->setObjectName("albumCoverMenu");
  coverMenu->setToolTipsVisible(true);
  automaticCoverAction = coverMenu->addAction("Download Cover Automatically");
  automaticCoverAction->setObjectName("autoDownloadCover");
  automaticCoverAction->setToolTip(
      "Search MusicBrainz and download a missing cover in the background. "
      "Clear matches are saved automatically; other results need review.");
  replaceCoverAction = coverMenu->addAction("Choose / Replace Cover…");
  replaceCoverAction->setObjectName("replaceDisplayedCover");
  coverMenu->addSeparator();
  auto *downloads = coverMenu->addAction("Background Downloads…");
  downloads->setObjectName("reviewBackgroundCovers");
  downloads->setEnabled(!db.readOnly());
  pauseCoverAction = coverMenu->addAction("Pause Background Downloads");
  pauseCoverAction->setObjectName("pauseBackgroundCovers");
  connect(cover, &QToolButton::clicked, this, [this] {
    guarded([&] {
      // Freeze the pictured album while the menu is open, even if playback
      // advances to another track before the listener chooses an action.
      coverMenu->setProperty("trackId", displayedCoverTrack);
      auto t = displayedCoverTrack ? db.track(displayedCoverTrack) : Track{};
      bool editable = t.id > 0 && !t.removed && !db.readOnly();
      automaticCoverAction->setEnabled(
          editable && !t.album.trimmed().isEmpty() && !db.hasCover(t.id));
      replaceCoverAction->setEnabled(editable);
      pauseCoverAction->setEnabled(backgroundLookup &&
                                   backgroundLookup->running());
      coverMenu->popup(cover->mapToGlobal(QPoint(0, 0)));
    });
  });
  connect(automaticCoverAction, &QAction::triggered, this, [this] {
    guarded([&] {
      auto id = coverMenu->property("trackId").toLongLong();
      if (id > 0 && !db.readOnly())
        backgroundCovers().enqueueAutomatic(coverAlbums(db, {id}, true));
    });
  });
  connect(replaceCoverAction, &QAction::triggered, this, [this] {
    guarded([&] {
      showCoverDialog(false, {coverMenu->property("trackId").toLongLong()});
    });
  });
  connect(downloads, &QAction::triggered, this,
          [this] { guarded([&] { showBackgroundCovers(); }); });
  connect(pauseCoverAction, &QAction::triggered, this, [this] {
    if (backgroundLookup)
      backgroundLookup->pause();
  });
  auto *bottom = new QHBoxLayout;
  layout->addLayout(bottom);
  bottom->addWidget(cover);
  status = new QLabel("Your library is empty. Choose folders to get started.");
  status->setWordWrap(true);
  bottom->addWidget(status, 1);
  coverActivity = new QToolButton;
  coverActivity->setObjectName("backgroundCoverActivity");
  coverActivity->setText("Cover downloads");
  coverActivity->hide();
  bottom->addWidget(coverActivity);
  connect(coverActivity, &QToolButton::clicked, this,
          [this] { guarded([&] { showBackgroundCovers(); }); });
  auto *q = new QPushButton("Up Next");
  auto *v = new QPushButton("Visualize");
  bottom->addWidget(q);
  bottom->addWidget(v);
  connect(q, &QPushButton::clicked, this,
          [this] { queueDock->setVisible(!queueDock->isVisible()); });
  connect(v, &QPushButton::clicked, this, [this] { showVisualizer(false); });
  draftDock = new QDockWidget("Playlist Draft", this);
  draftDock->setObjectName("draftDock");
  auto *dw = new QWidget;
  auto *dl = new QVBoxLayout(dw);
  dl->addWidget(new QLabel("Browse the library while building this draft."));
  draft = new QTreeWidget;
  draft->setHeaderLabels({"Album groups and tracks"});
  draft->setDragDropMode(QAbstractItemView::DragDrop);
  draft->setDefaultDropAction(Qt::MoveAction);
  draft->viewport()->installEventFilter(this);
  draft->setSelectionMode(QAbstractItemView::ExtendedSelection);
  dl->addWidget(draft);
  auto *dbuttons = new QGridLayout;
  dl->addLayout(dbuttons);
  int n = 0;
  for (auto text : {"Add Selection", "Add Album Groups", "Move Up", "Move Down",
                    "Remove", "Undo", "Save Draft", "Discard"}) {
    auto *b = new QPushButton(text);
    dbuttons->addWidget(b, n / 2, n % 2);
    ++n;
    connect(b, &QPushButton::clicked, this, [this, text] {
      guarded([&] {
        auto snapshot = [&] {
          QJsonArray a;
          for (int i = 0; i < draft->topLevelItemCount(); ++i) {
            auto *x = draft->topLevelItem(i);
            QJsonArray children;
            for (int k = 0; k < x->childCount(); ++k)
              children << x->child(k)->data(0, Qt::UserRole).toLongLong();
            a << QJsonObject{{"title", x->text(0)},
                             {"id", x->data(0, Qt::UserRole).toLongLong()},
                             {"children", children}};
          }
          return a;
        };
        QString cmd = text;
        if (cmd != "Undo" && cmd != "Save Draft")
          draft->setProperty("undo", snapshot().toVariantList());
        if (cmd == "Add Selection")
          addDraft(selected());
        else if (cmd == "Add Album Groups")
          addDraft(selected(), true);
        else if (cmd == "Move Up")
          draftMove(-1);
        else if (cmd == "Move Down")
          draftMove(1);
        else if (cmd == "Remove") {
          auto items = draft->selectedItems();
          for (auto x : items)
            if (!x->parent() || !items.contains(x->parent()))
              delete x;
        } else if (cmd == "Save Draft")
          saveDraft();
        else if (cmd == "Discard")
          draft->clear();
        else if (cmd == "Undo") {
          auto a =
              QJsonArray::fromVariantList(draft->property("undo").toList());
          draft->clear();
          for (auto v : a) {
            auto o = v.toObject();
            auto *x = new QTreeWidgetItem(draft, {o["title"].toString()});
            x->setData(0, Qt::UserRole, o["id"].toInteger());
            for (auto id : o["children"].toArray()) {
              auto t = db.track(id.toInteger());
              auto *y = new QTreeWidgetItem(x, {t.title});
              y->setData(0, Qt::UserRole, t.id);
            }
            x->setExpanded(true);
          }
        }
      });
    });
  }
  draftDock->setWidget(dw);
  addDockWidget(Qt::RightDockWidgetArea, draftDock);
  draftDock->hide();
  queueDock = new QDockWidget("Up Next", this);
  queueDock->setObjectName("queueDock");
  auto *qw = new QWidget;
  auto *ql = new QVBoxLayout(qw);
  queueList = new DropList;
  queueList->setAccessibleName("Queue occurrences");
  ql->addWidget(queueList);
  auto *qb = new QHBoxLayout;
  ql->addLayout(qb);
  for (auto text : {"Up", "Down", "Remove", "Clear Upcoming", "Undo"}) {
    auto *b = new QPushButton(text);
    qb->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, text] {
      guarded([&] {
        auto items = queueList->selectedItems();
        QVector<int> rows;
        for (auto *i : items)
          rows << queueList->row(i);
        if (QString(text) == "Clear Upcoming")
          queue.clearUpcoming();
        else if (QString(text) == "Undo")
          queue.undo();
        else if (QString(text) == "Remove")
          queue.remove(rows);
        else if (!rows.isEmpty())
          queue.move(rows[0], rows[0] + (QString(text) == "Up" ? -1 : 1));
        rebuildPlan(audio.playing(), audio.position());
        refreshQueue();
      });
    });
  }
  queueDock->setWidget(qw);
  addDockWidget(Qt::BottomDockWidgetArea, queueDock);
  queueDock->hide();
  connect(queueList, &DropList::tracksDropped, this, [this](auto ids) {
    queue.append(db.tracks(ids));
    rebuildPlan(audio.playing(), audio.position());
    refreshQueue();
  });
  connect(queueList->model(), &QAbstractItemModel::rowsMoved, this,
          [this](auto, int from, int, auto, int dest) {
            guarded([&] {
              queue.move(from, dest > from ? dest - 1 : dest);
              rebuildPlan(audio.playing(), audio.position());
              refreshQueue();
            });
          });
}
void MainWindow::menus() {
  auto *f = menuBar()->addMenu("File");
  action(f, "Restore Saved Track Order", "", [&] {
    sortColumn = -1;
    table->horizontalHeader()->setSortIndicatorShown(false);
    search->clear();
    year->clear();
    folder->clear();
    for (auto w : {genres, artists, albums})
      w->setCurrentRow(0);
    filter();
  });
  for (auto mode :
       {QString("Open Profile…"), QString("Open Profile Read-only…"),
        QString("Create Portable Profile…")})
    action(f, mode, "", [this, mode] {
      auto path = QFileDialog::getExistingDirectory(
          this, mode + " — choose an application folder outside music folders");
      if (path.isEmpty())
        return;
      if (mode.startsWith("Create") &&
          !QDir(path)
               .entryList(QDir::AllEntries | QDir::Hidden |
                          QDir::NoDotAndDotDot)
               .isEmpty())
        throw Error("Choose an empty folder for a new profile.");
      QStringList arguments{"--profile", path};
      if (mode.startsWith("Create"))
        arguments << "--create-profile";
      if (mode.contains("Read-only"))
        arguments << "--read-only";
      audio.pause();
      flushEvents();
      if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                   arguments))
        throw Error("Cannot launch the selected profile.");
      close();
    });
  action(f, "Scan Selected Folders…", "Ctrl+Shift+I", [&] {
    if (Dialogs::scan(this, db)) {
      refresh();
      scheduleAnalysis();
    }
  });
  action(f, "Open for Playback…", "Ctrl+O", [&] {
    auto p = QFileDialog::getOpenFileName(this, "Open once for playback");
    if (!p.isEmpty())
      openOnce(p);
  });
  action(f, "Rip Audio CD…", "", [this] {
    showCdRipper();
  });
  action(f, "Import M3U8…", "", [&] {
    auto p = QFileDialog::getOpenFileName(this, "Import local playlist", {},
                                          "M3U8 (*.m3u8 *.m3u)");
    if (p.isEmpty())
      return;
    QStringList unmatched;
    auto ids = db.importM3u(p, unmatched);
    auto n = Dialogs::name(this, "Name Imported Playlist",
                           QFileInfo(p).completeBaseName());
    if (n) {
      db.createPlaylist(*n, ids);
      refresh();
    }
    if (!unmatched.isEmpty())
      Dialogs::message(this, "Unresolved Playlist Entries",
                       "These references were not opened. Start a separate "
                       "scan if needed.\n" +
                           unmatched.join('\n'));
  });
  action(f, "Export M3U8…", "", [&] {
    auto ids = selected();
    if (ids.isEmpty())
      ids = model->ids;
    auto p = QFileDialog::getSaveFileName(this, "Export local references", {},
                                          "M3U8 (*.m3u8)");
    if (p.isEmpty())
      return;
    if (!Dialogs::confirm(this, "Export Paths",
                          "This playlist includes private file paths. Export "
                          "to the selected file?"))
      return;
    db.exportM3u(p, ids, QFileInfo::exists(p));
  });
  f->addSeparator();
  action(f, "Backup Library…", "", [&] { backup(); });
  action(f, "Restore Backup…", "", [&] { restore(); });
  action(f, "Save Session…", "Ctrl+Shift+S", [&] { saveSession(); });
  action(f, "Restore Session…", "", [&] { loadSession(); });
  action(f, "Quit", "Ctrl+Q", [&] { close(); });
  auto *e = menuBar()->addMenu("Edit");
  action(e, "Undo", "Ctrl+Z", [&] {
    bool coverChange = db.undoLabel() == "Change album covers";
    db.undo();
    if (coverChange) {
      updateCover();
      table->viewport()->update();
    } else
      refresh();
  });
  action(e, "New Playlist from Selection", "Ctrl+N", [&] { newPlaylist(); });
  action(e, "Add to Playlist…", "Ctrl+Shift+A", [&] { addToPlaylists(); });
  action(e, "Remove from Several Playlists…", "",
         [&] { addToPlaylists(false); });
  action(e, "Remove from Playlist", "Backspace", [&] { removeFromPlaylist(); });
  action(e, "Move Playlist Entry Up", "Alt+Up", [&] { editPlaylistOrder(-1); });
  action(e, "Move Playlist Entry Down", "Alt+Down",
         [&] { editPlaylistOrder(1); });
  action(e, "Track Details…", "Ctrl+I", [&] {
    Dialogs::details(this, db, selected(), audio.outputDescription());
    refresh();
  });
  action(e, "Toggle Favorite", "Ctrl+L", [&] {
    for (auto id : selected()) {
      auto t = db.track(id);
      t.favorite = !t.favorite;
      db.update(t);
    }
    refresh();
  });
  action(e, "Locate File…", "", [&] {
    auto ids = selected();
    if (ids.size() != 1)
      throw Error("Select one missing track to relink.");
    auto p = QFileDialog::getOpenFileName(this, "Locate replacement file");
    if (p.isEmpty())
      return;
    Decoder d(p);
    db.relink(ids[0], d.metadata());
    refresh();
  });
  action(e, "Remove from Library…", "", [&] {
    auto ids = selected();
    if (ids.isEmpty())
      return;
    if (Dialogs::confirm(
            this, "Remove from Library",
            QString("Remove %1 library entries? Files stay on disk. Playlist "
                    "positions remain recoverable, including locked lists. "
                    "Undo restores the entries.")
                .arg(ids.size()))) {
      db.removeTracks(ids);
      refresh();
    }
  });
  action(e, "Preferences…", "Ctrl+,", [&] { preferences(); });
  auto *l = menuBar()->addMenu("Library");
  auto covers = [this](bool bulk) {
    if (!bulk && selected().isEmpty())
      throw Error("Select a song from the album first.");
    showCoverDialog(bulk, selected());
  };
  action(l, "Find Missing Covers…", "", [covers] { covers(true); });
  action(l, "Change Album Cover…", "", [covers] { covers(false); });

  action(l, "Manage Playlists…", "Ctrl+Shift+M", [&] {
    Dialogs::managePlaylists(
        this, db,
        [&](auto lists) {
          QVector<Id> ids;
          for (auto id : lists)
            ids += db.resolve(id);
          queue.replace(db.tracks(ids));
          startQueue(queue.advance());
        },
        [&](Id id) {
          view = "Playlist";
          playlistId = id;
          filter();
        });
    refresh();
  });
  action(l, "New Smart Playlist…", "", [&] {
    auto rules = Dialogs::rules(this, db);
    if (rules) {
      auto n = Dialogs::name(this, "Smart Playlist Name");
      if (n) {
        db.createPlaylist(*n, {}, *rules);
        refresh();
      }
    }
  });
  action(l, "Save Search as Smart Playlist…", "", [&] {
    auto n = Dialogs::name(this, "Save Search");
    if (n) {
      db.createPlaylist(*n, {}, {{"search", search->text()}});
      refresh();
    }
  });
  action(l, "Edit Smart Rules…", "", [&] { editSmart(); });
  action(l, "Freeze Current View as Playlist…", "", [&] {
    auto n = Dialogs::name(this, "Save as Regular Playlist");
    if (n) {
      db.createPlaylist(*n, model->ids);
      refreshSidebar();
    }
  });
  action(l, "Show Containing Playlists…", "", [&] { containing(); });
  action(l, "Find Playlists…", "", [&] { finder(); });
  action(l, "Add Albums to Collection…", "", [&] {
    Dialogs::collections(this, db, selected());
    refresh();
  });
  action(l, "Edit Album Collection…", "", [&] {
    const auto collectionName = view == "Album Collections" && browseFiltered
                                    ? browseValue
                                    : collection;
    if (collectionName.isEmpty())
      throw Error("Open an album collection first.");
    QDialog d(this);
    d.setWindowTitle("Edit Album Collection");
    auto *l = new QVBoxLayout(&d);
    auto *list = new QListWidget;
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (auto key : db.collections().value(collectionName)) {
      Query q;
      q.where += " AND release_key=?";
      q.parameters << key;
      auto ids = db.select(q);
      auto *i = new QListWidgetItem(
          ids.isEmpty() ? key : db.track(ids.first()).album, list);
      i->setData(Qt::UserRole, key);
    }
    l->addWidget(list);
    auto *row = new QHBoxLayout;
    l->addLayout(row);
    for (auto text : {"Up", "Down", "Remove"}) {
      auto *b = new QPushButton(text);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, &d, [&, text] {
        int at = list->currentRow();
        if (at < 0)
          return;
        if (QString(text) == "Remove")
          delete list->takeItem(at);
        else {
          int dest = std::clamp(at + (QString(text) == "Up" ? -1 : 1), 0,
                                list->count() - 1);
          auto i = list->takeItem(at);
          list->insertItem(dest, i);
          list->setCurrentRow(dest);
        }
      });
    }
    auto *b =
        new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    l->addWidget(b);
    connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() == QDialog::Accepted) {
      QStringList keys;
      for (int i = 0; i < list->count(); ++i)
        keys << list->item(i)->data(Qt::UserRole).toString();
      db.saveCollection(collectionName, keys);
      refresh();
    }
  });
  action(l, "Check Album…", "", [&] {
    auto ids = selected();
    if (!ids.isEmpty())
      Dialogs::message(this, "Check Album",
                       db.checkAlbum(db.track(ids[0]).releaseKey));
  });
  action(l, "Review Duplicates…", "", [&] {
    Dialogs::duplicates(this, db);
    refresh();
  });
  action(l, "Listening History…", "", [&] {
    flushEvents();
    Dialogs::history(this, db);
    refresh();
  });
  auto *pause = action(l, "Pause History", "", [&] {
    flushEvents();
    db.setSetting("historyPaused",
                  !db.setting("historyPaused", false).toBool());
    actions["Pause History"]->setChecked(
        db.setting("historyPaused", false).toBool());
  });
  pause->setCheckable(true);
  pause->setChecked(db.setting("historyPaused", false).toBool());
  auto *p = menuBar()->addMenu("Playback");
  action(p, "Play / Pause", "Space", [&] { togglePlay(); });
  auto selectedAction =
      action(p, "Play Selected", "Return", [&] { playSelection(); });
  selectedAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
  table->addAction(selectedAction);
  action(p, "Next", "Ctrl+Right", [&] { next(); });
  action(p, "Previous", "Ctrl+Left", [&] { previous(); });
  action(p, "Play Next", "Ctrl+Shift+Right", [&] {
    queue.append(db.tracks(selected()), true);
    rebuildPlan(audio.playing(), audio.position());
    refreshQueue();
  });
  action(p, "Play Last", "", [&] {
    queue.append(db.tracks(selected()));
    rebuildPlan(audio.playing(), audio.position());
    refreshQueue();
  });
  action(p, "Save Queue as Playlist…", "", [&] {
    if (queue.omitted())
      Dialogs::message(
          this, "One-time Files Omitted",
          QString("%1 one-time files will not be saved.").arg(queue.omitted()));
    auto n = Dialogs::name(this, "Save Queue");
    if (n) {
      db.createPlaylist(*n, queue.saveable());
      refreshSidebar();
    }
  });
  action(p, "Bookmarks…", "Ctrl+B", [&] { bookmarks(); });
  action(p, "A–B Repeat…", "", [&] {
    bool ok;
    double a = QInputDialog::getDouble(this, "A–B Repeat",
                                       "Start in seconds (−1 clears)",
                                       audio.position(), -1, 604800, 2, &ok);
    if (!ok)
      return;
    double b =
        a < 0 ? -1
              : QInputDialog::getDouble(this, "A–B Repeat", "End in seconds",
                                        a + 10, a + .01, 604800, 2, &ok);
    if (ok)
      audio.setAB(a, b);
  });
  action(p, "Stop After This Track", "", [&] {
    stopBoundary = true;
    audio.stopAfter(audio.currentItem());
  });
  action(p, "Sleep Timer…", "", [&] { timerDialog(); });
  action(p, "Equalizer…", "Ctrl+E", [&] { equalizer(); });
  action(p, "Measure Selected Loudness…", "", [&] { analyze(); });
  action(p, "Cancel Loudness Analysis", "", [&] {
    analysisCancel = true;
    pendingAnalysis.clear();
    status->setText("Loudness analysis canceled.");
  });
  for (auto pair : {std::pair{Qt::Key_MediaPlay, "Play / Pause"},
                    {Qt::Key_MediaPause, "Play / Pause"},
                    {Qt::Key_MediaNext, "Next"},
                    {Qt::Key_MediaPrevious, "Previous"}}) {
    auto *a = new QAction(this);
    a->setShortcut(QKeySequence(pair.first));
    addAction(a);
    connect(a, &QAction::triggered, actions[pair.second], &QAction::trigger);
  }
  auto *v = menuBar()->addMenu("View");
  action(v, "Focus Search", "Ctrl+F", [&] {
    search->setFocus();
    search->selectAll();
  });
  action(v, "Column Browser", "Ctrl+Shift+B",
         [&] { browser->setVisible(!browser->isVisible()); });
  action(v, "Cover Art", "", [&] { cover->setVisible(!cover->isVisible()); });
  action(v, "Artwork Rows", "", [&] {
    model->artView = !model->artView;
    table->verticalHeader()->setDefaultSectionSize(
        model->artView ? 72 : db.setting("rowHeight", 27).toInt());
    table->setIconSize(QSize(64, 64));
    table->viewport()->update();
  });
  v->addAction(draftDock->toggleViewAction());
  v->addAction(queueDock->toggleViewAction());
  action(v, "Mini-player", "Ctrl+Shift+P", [&] { miniPlayer(); });
  action(v, "Music Responsive Visualizer", "Ctrl+Shift+V",
         [&] { showVisualizer(false); });
  action(v, "Ambient Visualizer", "", [&] { showVisualizer(true); });
  auto *cols = v->addMenu("Track Columns");
  auto names = TrackModel::columns();
  for (int i = 0; i < names.size(); ++i) {
    auto *a = cols->addAction(names[i]);
    a->setCheckable(true);
    a->setChecked(!table->isColumnHidden(i));
    connect(a, &QAction::toggled, this,
            [this, i](bool on) { table->setColumnHidden(i, !on); });
  }
  auto *h = menuBar()->addMenu("Help");
  action(h, "Offline Help", "F1", [&] {
    QFile file(":/help.md");
    if (!file.open(QIODevice::ReadOnly))
      throw Error("Offline help is unavailable.");
    QDialog d(this);
    d.setWindowTitle("Gene’s Jukebox · Offline Help");
    d.resize(800, 650);
    auto *l = new QVBoxLayout(&d);
    auto *t = new QTextBrowser;
    t->setOpenExternalLinks(false);
    t->setMarkdown(QString::fromUtf8(file.readAll()));
    l->addWidget(t);
    d.exec();
  });
  action(h, "About Gene’s Jukebox", "", [&] { showAbout(); });
  action(h, "Spotify Integration Status", "", [&] {
    Dialogs::message(
        this, "Spotify Unavailable",
        "This standalone build includes no Spotify adapter, credentials, "
        "requests, or catalog. The required coding-tool and "
        "combined-application permission review remains unresolved. See "
        "docs/spotify-review.md. Local playback is fully independent.");
  });
  table->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(table, &QWidget::customContextMenuRequested, this,
          [this](QPoint point) {
            QMenu m;
            for (auto key :
                 {"Play Selected", "Play Next", "Play Last",
                  "New Playlist from Selection", "Add to Playlist…",
                  "Track Details…", "Change Album Cover…",
                  "Find Missing Covers…", "Show Containing Playlists…",
                  "Toggle Favorite", "Locate File…", "Remove from Playlist"})
              m.addAction(actions[key]);
            m.exec(table->viewport()->mapToGlobal(point));
          });
}
QVector<Id> MainWindow::selected() const {
  QVector<Id> ids;
  auto rows = table->selectionModel()->selectedRows();
  std::sort(rows.begin(), rows.end(),
            [](auto a, auto b) { return a.row() < b.row(); });
  for (auto i : rows)
    ids << model->ids.value(i.row());
  return ids;
}
void MainWindow::refreshSidebar() {
  updating = true;
  QSet<QString> expanded;
  for (QTreeWidgetItemIterator it(sidebar); *it; ++it)
    if ((*it)->isExpanded())
      expanded.insert((*it)->data(0, Qt::UserRole).toString() + "/" +
                      (*it)->data(0, Qt::UserRole + 1).toString());
  sidebar->clear();
  for (auto name : {"Music", "Albums", "Album Collections", "Artists",
                    "Favorites", "Folders", "Up Next", "History",
                    "Never Played", "Unfinished", "Not in Playlists"}) {
    auto *i = new QTreeWidgetItem(sidebar, {name});
    i->setData(0, Qt::UserRole, QString(name));
    if (QString(name) == "Album Collections")
      for (auto collection : db.collections().keys()) {
        auto *c = new QTreeWidgetItem(i, {collection});
        c->setData(0, Qt::UserRole, "Collection");
        c->setData(0, Qt::UserRole + 1, collection);
      }
    if (QString(name) == "Folders") {
      QSet<QString> paths;
      for (auto r : db.sql("SELECT path FROM tracks WHERE removed=0"))
        paths.insert(QFileInfo(r[0].toString()).absolutePath());
      auto sorted = paths.values();
      std::sort(sorted.begin(), sorted.end());
      for (const auto &path : sorted) {
        auto *c = new QTreeWidgetItem(i, {path});
        c->setData(0, Qt::UserRole, "Folder");
        c->setData(0, Qt::UserRole + 1, path);
      }
    }
  }
  auto *regular = new QTreeWidgetItem(sidebar, {"Playlists"});
  regular->setData(0, Qt::UserRole, "Playlists");
  auto *smart = new QTreeWidgetItem(sidebar, {"Smart Playlists"});
  smart->setData(0, Qt::UserRole, "Smart Playlists");
  for (auto p : db.playlists()) {
    auto *i = new QTreeWidgetItem(p.smart ? smart : regular,
                                  {p.name + (p.locked ? " 🔒" : "")});
    i->setData(0, Qt::UserRole, "Playlist");
    i->setData(0, Qt::UserRole + 1, p.id);
  }
  regular->setExpanded(true);
  smart->setExpanded(true);
  for (QTreeWidgetItemIterator it(sidebar); *it; ++it)
    if (expanded.contains((*it)->data(0, Qt::UserRole).toString() + "/" +
                          (*it)->data(0, Qt::UserRole + 1).toString()))
      (*it)->setExpanded(true);
  syncSidebarSelection();
  updating = false;
}
void MainWindow::syncSidebarSelection() {
  for (QTreeWidgetItemIterator it(sidebar); *it; ++it) {
    auto *item = *it;
    if (item->data(0, Qt::UserRole).toString() != view)
      continue;
    auto detail = item->data(0, Qt::UserRole + 1);
    if ((view == "Playlist" && detail.toLongLong() != playlistId) ||
        (view == "Collection" && detail.toString() != collection) ||
        (view == "Folder" && detail.toString() != folder->text()))
      continue;
    sidebar->setCurrentItem(item);
    for (auto parent = item->parent(); parent; parent = parent->parent())
      parent->setExpanded(true);
    return;
  }
}
void MainWindow::clearViewFilters() {
  QSignalBlocker searchBlock(search), yearBlock(year), folderBlock(folder);
  search->clear();
  year->clear();
  folder->clear();
  searching = false;
  beforeSearch.clear();
  for (auto list : {genres, artists, albums}) {
    QSignalBlocker block(list);
    list->setCurrentRow(0);
  }
  filterTimer.stop();
  facetTimer.stop();
}
void MainWindow::refreshBrowseGroups() {
  QSignalBlocker block(browseGroups);
  browseGroups->clear();
  bool visible =
      QStringList{"Artists", "Albums", "Album Collections", "Folders"}.contains(
          view);
  browseGroups->setVisible(visible);
  splitAlbumsByArtist->setVisible(view == "Albums");
  if (!visible)
    return;
  const bool combinedAlbums =
      view == "Albums" && !splitAlbumsByArtist->isChecked();
  const int countColumn = combinedAlbums ? 2 : 1;
  browseGroups->setColumnCount(combinedAlbums ? 3 : 2);
  browseGroups->setMinimumWidth(combinedAlbums ? 300 : 200);
  browseGroups->setMaximumWidth(combinedAlbums ? 600 : 360);
  QString noun =
      view == "Artists" ? "Artist"
      : view == "Albums"
          ? (splitAlbumsByArtist->isChecked() ? "Album / artist" : "Album")
      : view == "Folders" ? "Indexed folder"
                          : "Collection";
  browseGroups->setHeaderLabels(combinedAlbums
                                    ? QStringList{noun, "Artists", "Tracks"}
                                    : QStringList{noun, "Tracks"});
  browseGroups->header()->setStretchLastSection(false);
  browseGroups->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  if (combinedAlbums)
    browseGroups->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  browseGroups->header()->setSectionResizeMode(countColumn,
                                               QHeaderView::ResizeToContents);
  auto all = new QTreeWidgetItem(browseGroups, {"All " + view.toLower()});
  auto add = [&](const QString &key, const QString &title, int count) {
    auto item = new QTreeWidgetItem(browseGroups, {title});
    item->setText(countColumn, QString::number(count));
    item->setData(0, Qt::UserRole, key);
    item->setToolTip(0, title);
    return item;
  };
  if (view == "Artists") {
    auto rows = db.sql(
        "SELECT gene_fold(coalesce(json_extract(data,'$.artist'),'')), "
        "min(coalesce(json_extract(data,'$.artist'),'')),count(*) FROM tracks "
        "WHERE removed=0 GROUP BY 1 ORDER BY 1");
    for (const auto &row : rows)
      add(row[0].toString(),
          row[1].toString().isEmpty() ? "Unknown artist" : row[1].toString(),
          row[2].toInt());
  } else if (combinedAlbums) {
    // Aggregate all displayed album groups at once, rather than querying each
    // row or conflating track artists with a compilation's album artist.
    QHash<QString, QStringList> albumArtists;
    const auto credits = db.sql(
        "WITH credits AS (SELECT " + albumBrowseGroup +
        " AS album_key,coalesce(nullif(trim(json_extract(data,'$.artist')),''),"
        "nullif(trim(json_extract(data,'$.albumArtist')),''),'') AS credit "
        "FROM tracks WHERE removed=0) "
        "SELECT album_key,min(credit),count(*) FROM credits "
        "GROUP BY album_key,gene_fold(credit) "
        "ORDER BY album_key,count(*) DESC,"
        "gene_fold(coalesce(nullif(min(credit),''),'Unknown "
        "artist')),min(credit)");
    for (const auto &credit : credits)
      albumArtists[credit[0].toString()]
          << (credit[1].toString().isEmpty() ? "Unknown artist"
                                             : credit[1].toString());
    const auto rows = db.sql(
        "SELECT " + albumBrowseGroup +
        ",min(json_extract(data,'$.album')),"
        "min(json_extract(data,'$.edition')),count(*),"
        "json_group_array(DISTINCT release_key) FROM tracks WHERE removed=0 "
        "GROUP BY " +
        albumBrowseGroup + " ORDER BY " + albumBrowseGroup);
    for (const auto &row : rows) {
      QString label =
          row[1].toString().isEmpty() ? "Unknown album" : row[1].toString();
      if (!row[2].toString().isEmpty())
        label += " · " + row[2].toString();
      auto item = add(row[0].toString(), label, row[3].toInt());
      const auto names = albumArtists.value(row[0].toString()).join(", ");
      item->setText(1, names);
      item->setToolTip(1, names);
      QStringList releases;
      for (const auto &key :
           QJsonDocument::fromJson(row[4].toString().toUtf8()).array())
        releases << key.toString();
      std::sort(releases.begin(), releases.end());
      item->setData(0, Qt::UserRole + 1, releases);
    }
  } else if (view == "Albums") {
    auto rows = db.sql(
        "SELECT release_key,min(json_extract(data,'$.album')),"
        "min(coalesce(nullif(json_extract(data,'$.albumArtist'),''),"
        "json_extract(data,'$.artist'))),min(json_extract(data,'$.edition')),"
        "count(*) FROM tracks WHERE removed=0 GROUP BY release_key "
        "ORDER BY "
        "gene_fold(min(json_extract(data,'$.album'))),2,3,4,release_key");
    for (const auto &row : rows) {
      QString label =
          row[1].toString().isEmpty() ? "Unknown album" : row[1].toString();
      if (!row[2].toString().isEmpty())
        label += " · " + row[2].toString();
      if (!row[3].toString().isEmpty())
        label += " · " + row[3].toString();
      add(row[0].toString(), label, row[4].toInt());
    }
  } else if (view == "Album Collections") {
    const auto collections = db.collections();
    for (auto it = collections.begin(); it != collections.end(); ++it)
      add(it.key(), it.key(), db.collectionTracks(it.key()).size());
  } else {
    QMap<QString, int> paths;
    for (const auto &row : db.sql("SELECT path FROM tracks WHERE removed=0"))
      ++paths[QFileInfo(row[0].toString()).absolutePath()];
    const auto direct = paths;
    for (auto it = direct.begin(); it != direct.end(); ++it) {
      auto parent = QFileInfo(it.key()).absolutePath();
      while (parent != it.key()) {
        if (paths.contains(parent))
          paths[parent] += it.value();
        const auto next = QFileInfo(parent).absolutePath();
        if (next == parent)
          break;
        parent = next;
      }
    }
    for (auto it = paths.begin(); it != paths.end(); ++it)
      add(it.key(), it.key(), it.value());
  }
  auto selected = all;
  if (browseFiltered)
    for (int row = 1; row < browseGroups->topLevelItemCount(); ++row) {
      auto item = browseGroups->topLevelItem(row);
      if (item->data(0, Qt::UserRole).toString() == browseValue ||
          item->data(0, Qt::UserRole + 1)
              .toStringList()
              .contains(browseValue)) {
        selected = item;
        browseValue = item->data(0, Qt::UserRole).toString();
        break;
      }
    }
  browseFiltered = selected != all;
  if (!browseFiltered)
    browseValue.clear();
  browseGroups->setCurrentItem(selected);
}
void MainWindow::selectView(QTreeWidgetItem *i) {
  auto destination = i->data(0, Qt::UserRole).toString();
  if (destination == "Up Next" || destination == "History" ||
      destination == "Playlists" || destination == "Smart Playlists") {
    if (destination == "Up Next")
      queueDock->show();
    else if (destination == "History")
      Dialogs::history(this, db);
    else
      actions["Manage Playlists…"]->trigger();
    syncSidebarSelection();
    return;
  }
  saveLayout();
  view = destination;
  playlistId = 0;
  collection.clear();
  browseFiltered = false;
  browseValue.clear();
  clearViewFilters();
  if (view == "Playlist")
    playlistId = i->data(0, Qt::UserRole + 1).toLongLong();
  if (view == "Collection")
    collection = i->data(0, Qt::UserRole + 1).toString();
  if (view == "Folder")
    folder->setText(i->data(0, Qt::UserRole + 1).toString());
  if (view == "Folders" || view == "Album Collections")
    i->setExpanded(true);
  restoreLayout();
  refreshBrowseGroups();
  facets();
  filter();
}
Query MainWindow::viewQuery() const {
  Query q;
  if (view == "Favorites")
    q.where += " AND json_extract(data,'$.favorite')=1";
  if (view == "Never Played")
    q.where += " AND coalesce(json_extract(data,'$.plays'),0)=0";
  if (view == "Unfinished")
    q.where += " AND coalesce(json_extract(data,'$.position'),0)>0";
  if (view == "Not in Playlists")
    q.where +=
        " AND NOT EXISTS(SELECT 1 FROM occurrences WHERE track_id=tracks.id)";
  if (browseFiltered && view == "Artists") {
    q.where += " AND gene_fold(coalesce(json_extract(data,'$.artist'),''))=?";
    q.parameters << browseValue;
  }
  if (browseFiltered && view == "Albums") {
    if (splitAlbumsByArtist->isChecked())
      q.where += " AND release_key=?";
    else
      q.where += " AND " + albumBrowseGroup + "=?";
    q.parameters << browseValue;
  }
  if (browseFiltered && view == "Folders") {
    QString prefix = QDir::cleanPath(browseValue) + "/";
    q.where += " AND substr(path,1,length(?))=?";
    q.parameters << prefix << prefix;
  }
  return q;
}
void MainWindow::filter() {
  Query q = searchQuery(search->text());
  bool global = !search->text().isEmpty() && scope->currentIndex() == 0;
  if (!global) {
    auto context = viewQuery();
    q.where += " AND (" + context.where + ")";
    q.parameters += context.parameters;
    for (auto pair : {std::pair{genres, QString("genre")},
                      {artists, QString("artist")},
                      {albums, QString("album")}}) {
      auto s = pair.first->currentItem() ? pair.first->currentItem()->text()
                                         : QString();
      if (!s.isEmpty() && s != "All") {
        q.where +=
            " AND gene_fold(json_extract(data,'$." + pair.second + "'))=?";
        q.parameters << fold(s);
      }
    }
    if (!year->text().isEmpty()) {
      auto y = searchQuery("year:" + year->text());
      q.where += " AND (" + y.where + ")";
      q.parameters += y.parameters;
    }
    if (!folder->text().isEmpty()) {
      q.where += " AND substr(path,1,length(?))=?";
      QString prefix = QDir::cleanPath(folder->text()) + "/";
      q.parameters << prefix << prefix;
    }
  }
  if (!global && (view == "Artists" || view == "Albums")) {
    q.order = "gene_fold(json_extract(data,'$.album')),"
              "release_key,json_extract(data,'$.disc'),json_extract(data,'$."
              "track'),id";
    if (view == "Artists")
      q.order.prepend("gene_fold(json_extract(data,'$.artist')),");
    else if (!splitAlbumsByArtist->isChecked())
      q.order = albumBrowseGroup +
                ",json_extract(data,'$.disc'),"
                "json_extract(data,'$.track'),release_key,id";
  }
  double duration = 0;
  auto ids = db.select(q, &duration);
  if (!global &&
      (playlistId || !collection.isEmpty() || view == "Album Collections")) {
    QVector<Id> original;
    if (playlistId)
      original = db.resolve(playlistId);
    else if (!collection.isEmpty())
      original = db.collectionTracks(collection);
    else if (browseFiltered)
      original = db.collectionTracks(browseValue);
    else {
      QSet<Id> seen;
      for (const auto &name : db.collections().keys())
        for (auto id : db.collectionTracks(name))
          if (!seen.contains(id)) {
            seen.insert(id);
            original << id;
          }
    }
    if (search->text().isEmpty() && year->text().isEmpty() &&
        folder->text().isEmpty() &&
        (!genres->currentItem() || genres->currentItem()->text() == "All") &&
        (!artists->currentItem() || artists->currentItem()->text() == "All") &&
        (!albums->currentItem() || albums->currentItem()->text() == "All"))
      ids = original;
    else {
      QSet<Id> allowed(ids.begin(), ids.end());
      ids.clear();
      for (auto id : original)
        if (allowed.contains(id))
          ids << id;
    }
    auto sum = db.sql(
        "SELECT coalesce(sum(t.duration),0) FROM json_each(?) j JOIN tracks t "
        "ON t.id=j.value",
        {QString::fromUtf8(
            QJsonDocument(idsJson(ids)).toJson(QJsonDocument::Compact))});
    duration = sum[0][0].toDouble();
  }
  model->setIds(ids);
  if (sortColumn >= 0)
    model->sort(sortColumn, sortOrder);
  ids = model->ids;
  QString title = view;
  if (playlistId)
    title = db.playlist(playlistId).name;
  else if (!collection.isEmpty())
    title = "Collection · " + collection;
  else if (view == "Folder")
    title = "Folder · " + folder->text();
  if (browseFiltered && browseGroups->currentItem())
    title += " · " + browseGroups->currentItem()->text(0);
  else if (view == "Artists")
    title += " · Choose an artist to browse their songs";
  else if (view == "Albums")
    title += " · Choose an album to browse its tracks";
  else if (view == "Album Collections")
    title += " · Choose a collection";
  else if (view == "Folders")
    title += " · Choose an indexed folder";
  viewHeading->setText(global ? "Search results · Entire library" : title);
  splitAlbumsByArtist->setVisible(!global && view == "Albums");
  browseGroups->setVisible(
      !global &&
      QStringList{"Artists", "Albums", "Album Collections", "Folders"}.contains(
          view));
  status->setText(
      ids.isEmpty()
          ? (view == "Album Collections" && db.collections().isEmpty()
                 ? "No album collections yet. Select tracks in Music, then use "
                   "Library → Add Albums to Collection…."
                 : "No tracks in this view. Scan selected folders or clear "
                   "your filters.")
          : QString("%1 tracks · %2").arg(ids.size()).arg(timeText(duration)));
  if (search->text().isEmpty() && searching) {
    QSet<Id> wanted(beforeSearch.begin(), beforeSearch.end());
    QItemSelection selection;
    int start = -1;
    for (int row = 0; row <= ids.size(); ++row) {
      bool hit = row < ids.size() && wanted.contains(ids[row]);
      if (hit && start < 0)
        start = row;
      if (!hit && start >= 0) {
        selection.select(model->index(start, 0), model->index(row - 1, 0));
        start = -1;
      }
    }
    table->selectionModel()->select(selection, QItemSelectionModel::Select |
                                                   QItemSelectionModel::Rows);
    table->verticalScrollBar()->setValue(scrollBefore);
    searching = false;
  }
}
void MainWindow::facets() {
  if (updating)
    return;
  updating = true;
  auto context = viewQuery();
  if (playlistId || !collection.isEmpty() || view == "Album Collections") {
    QVector<Id> ids;
    if (playlistId)
      ids = db.resolve(playlistId);
    else if (!collection.isEmpty())
      ids = db.collectionTracks(collection);
    else if (browseFiltered)
      ids = db.collectionTracks(browseValue);
    else
      for (const auto &name : db.collections().keys())
        ids += db.collectionTracks(name);
    context.where += " AND id IN (SELECT value FROM json_each(?))";
    context.parameters << QString::fromUtf8(
        QJsonDocument(idsJson(ids)).toJson(QJsonDocument::Compact));
  }
  if (view == "Folder" && !folder->text().isEmpty()) {
    const auto prefix = QDir::cleanPath(folder->text()) + "/";
    context.where += " AND substr(path,1,length(?))=?";
    context.parameters << prefix << prefix;
  }
  QStringList clauses{context.where};
  QVariantList args = context.parameters;
  for (auto pair : {std::pair{genres, QString("genre")},
                    {artists, QString("artist")},
                    {albums, QString("album")}}) {
    auto *w = pair.first;
    QString chosen = w->currentItem() ? w->currentItem()->text() : "All";
    QString where = clauses.join(" AND ");
    auto rows = db.sql("SELECT DISTINCT json_extract(data,'$." + pair.second +
                           "') FROM tracks WHERE " + where +
                           " ORDER BY 1 COLLATE NOCASE",
                       args);
    w->clear();
    w->addItem("All");
    for (auto r : rows)
      if (!r[0].toString().isEmpty())
        w->addItem(r[0].toString());
    auto found = w->findItems(chosen, Qt::MatchExactly);
    w->setCurrentItem(found.isEmpty() ? w->item(0) : found[0]);
    if (found.isEmpty())
      chosen = "All";
    if (chosen != "All") {
      clauses << "gene_fold(json_extract(data,'$." + pair.second + "'))=?";
      args << fold(chosen);
    }
  }
  updating = false;
}
void MainWindow::refresh() {
  refreshSidebar();
  refreshBrowseGroups();
  facets();
  filter();
  updateCover();
}
void MainWindow::updateCover() {
  auto ids = selected();
  auto item = audio.currentItem();
  displayedCoverTrack = ids.size() == 1                   ? ids[0]
                        : item >= 0 && item < plan.size() ? plan[item].track.id
                                                          : 0;
  QPixmap image;
  QString description = "Select a library song for album cover actions.";
  if (displayedCoverTrack > 0) {
    auto t = db.track(displayedCoverTrack);
    if (t.removed)
      displayedCoverTrack = 0;
    else {
      image.loadFromData(db.coverImage(displayedCoverTrack));
      description = (t.album.isEmpty() ? "Unknown album" : t.album) + "\n" +
                    (t.albumArtist.isEmpty() ? t.artist : t.albumArtist) +
                    "\nClick for cover downloads and replacement.";
    }
  } else if (item >= 0 && item < plan.size()) {
    image.loadFromData(plan[item].track.artwork);
    description =
        "One-time playback — import into the library to save a cover.";
  }
  if (image.isNull())
    image.load(":/placeholder.png");
  cover->setIcon(QIcon(image));
  cover->setToolTip(db.readOnly() ? description + "\nProfile is read-only."
                                  : description);
  cover->setProperty("trackId", displayedCoverTrack);
}
CoverLookup &MainWindow::backgroundCovers() {
  if (db.readOnly())
    throw Error("Cover downloads need a writable library profile.");
  if (!backgroundLookup) {
    backgroundLookup =
        std::make_unique<CoverLookup>(db, this, coverTransport, 2);
    connect(backgroundLookup.get(), &CoverLookup::changed, this,
            [this] { updateCoverActivity(); });
    connect(backgroundLookup.get(), &CoverLookup::coversChanged, this, [this] {
      updateCover();
      table->viewport()->update();
    });
  }
  updateCoverActivity();
  return *backgroundLookup;
}
void MainWindow::updateCoverActivity() {
  if (!backgroundLookup)
    return;
  coverActivity->setVisible(!backgroundLookup->jobIds().isEmpty());
  coverActivity->setText(backgroundLookup->running() ? "Finding covers…"
                                                     : "Cover results…");
  coverActivity->setToolTip(backgroundLookup->progress());
}
void MainWindow::showCoverDialog(bool bulk, const QVector<Id> &tracks) {
  if (db.readOnly())
    throw Error("Cover changes need a writable library profile.");
  auto &dialog = bulk ? bulkCoverDialog : singleCoverDialog;
  if (bulk && dialog) {
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    return;
  }
  if (dialog)
    delete dialog.data();
  dialog = new CoverDialog(db, tracks, model->ids, bulk, this, coverTransport);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, &CoverDialog::coversChanged, this, [this] {
    updateCover();
    table->viewport()->update();
  });
  dialog->show();
}
void MainWindow::showBackgroundCovers() {
  auto &lookup = backgroundCovers();
  if (!backgroundCoverDialog) {
    backgroundCoverDialog =
        new CoverDialog(db, {}, {}, false, this, {}, &lookup);
    backgroundCoverDialog->setObjectName("backgroundCoverDialog");
    backgroundCoverDialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(backgroundCoverDialog, &CoverDialog::coversChanged, this, [this] {
      updateCover();
      table->viewport()->update();
    });
  }
  backgroundCoverDialog->show();
  backgroundCoverDialog->raise();
  backgroundCoverDialog->activateWindow();
}
void MainWindow::resetCoverDownloads() {
  if (backgroundLookup)
    backgroundLookup->pause();
  for (auto dialog :
       {bulkCoverDialog, singleCoverDialog, backgroundCoverDialog})
    if (dialog)
      delete dialog.data();
  backgroundLookup.reset();
  coverActivity->hide();
}
void MainWindow::newPlaylist() {
  auto ids = selected();
  auto n = Dialogs::name(this, "New Playlist from Selection");
  if (n) {
    db.createPlaylist(*n, ids);
    refreshSidebar();
  }
}
void MainWindow::addToPlaylists(bool add) {
  auto ids = selected();
  if (ids.isEmpty())
    return;
  auto lists = Dialogs::choosePlaylists(this, db, true);
  if (lists.isEmpty())
    return;
  bool skip = true;
  if (add) {
    QMessageBox box(this);
    box.setWindowTitle("Repeated Tracks");
    box.setText("How should existing tracks be handled?");
    auto *s = box.addButton("Skip Existing", QMessageBox::AcceptRole);
    auto *a = box.addButton("Add Again", QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != s && box.clickedButton() != a)
      return;
    skip = box.clickedButton() == s;
  }
  if (Dialogs::confirm(
          this, "Preview Playlist Changes",
          QString("%1 %2 selected tracks %3 %4 unlocked playlists?")
              .arg(add ? "Add" : "Remove")
              .arg(ids.size())
              .arg(add ? "to" : "from")
              .arg(lists.size()))) {
    db.bulkMembership(lists, ids, add, skip);
    refresh();
  }
}
void MainWindow::editSmart() {
  if (!playlistId)
    throw Error("Open a smart playlist first.");
  auto p = db.playlist(playlistId);
  if (!p.smart)
    throw Error("This is a regular playlist.");
  auto r = Dialogs::rules(this, db, p.rules, p.id);
  if (r) {
    p.rules = *r;
    db.editPlaylist(p);
    filter();
  }
}
void MainWindow::removeFromPlaylist() {
  if (!playlistId)
    throw Error("Open a regular playlist first.");
  auto p = db.playlist(playlistId);
  if (p.smart)
    throw Error("Edit smart rules to change matches.");
  auto rows = table->selectionModel()->selectedRows();
  QVector<int> positions;
  for (auto r : rows)
    positions << r.row();
  std::sort(positions.begin(), positions.end(), std::greater<int>());
  if (model->ids != p.tracks)
    throw Error("Clear filters and restore the saved order before removing "
                "occurrences.");
  for (int r : positions)
    p.tracks.removeAt(r);
  db.editPlaylist(p);
  filter();
}
void MainWindow::editPlaylistOrder(int direction) {
  if (draft->hasFocus()) {
    snapshotDraft();
    draftMove(direction);
    return;
  }
  if (!playlistId)
    throw Error("Open a regular playlist first.");
  auto p = db.playlist(playlistId);
  if (p.smart || p.tracks != model->ids)
    throw Error("Restore the saved regular playlist order before reordering.");
  auto rows = table->selectionModel()->selectedRows();
  if (rows.isEmpty())
    return;
  int from = rows.first().row(), to = from + direction;
  if (to < 0 || to >= p.tracks.size())
    return;
  p.tracks.move(from, to);
  db.editPlaylist(p);
  filter();
  table->selectRow(to);
}
void MainWindow::openOnce(const QString &path) {
  Decoder d(path);
  auto t = d.metadata();
  t.id = 0;
  queue.replace({t});
  startQueue(queue.advance());
}
void MainWindow::scanFolder(const QString &path) {
  if (Dialogs::scan(this, db, path)) {
    refresh();
    scheduleAnalysis();
  }
}
void MainWindow::playSelection() {
  const auto rows = table->selectionModel()->selectedRows();
  if (rows.size() == 1) {
    // Keep the visible order and the selected occurrence, including repeats.
    queue.replace(db.tracks(model->ids));
    startQueue(rows.first().row());
    return;
  }
  auto ids = selected();
  if (ids.isEmpty())
    ids = model->ids;
  if (ids.isEmpty())
    return;
  queue.replace(db.tracks(ids));
  startQueue(queue.advance());
}
void MainWindow::startQueue(int index, bool play, double position) {
  if (index < 0) {
    audio.pause();
    wasPlaying = false;
    return;
  }
  audio.setAB(-1, -1);
  queue.start(index);
  if (normalization && !queue.entries[index].track.loudness &&
      !queue.entries[index].track.trackGain)
    scheduleAnalysis({queue.entries[index].track});
  stopBoundary = false;
  pendingFailedTrack = false;
  rebuildPlan(play, position, false);
  refreshQueue();
}
void MainWindow::rebuildPlan(bool play, double position, bool preserveVisit) {
  audio.pause();
  flushEvents();
  QString oldOccurrence, oldVisit;
  if (preserveVisit && audio.currentItem() >= 0 &&
      audio.currentItem() < plan.size()) {
    oldOccurrence = plan[audio.currentItem()].occurrence;
    oldVisit = visits.value(audio.currentItem());
  }
  plan.clear();
  visits.clear();
  visitSeconds.clear();
  observedItem = -1;
  if (queue.current >= 0 && queue.current < queue.entries.size()) {
    plan << queue.entries[queue.current];
    if (queue.repeat != Repeat::One && queue.mode != Shuffle::Random)
      for (auto id : queue.remaining)
        for (auto e : queue.entries)
          if (e.occurrence == id)
            plan << e;
  }
  audio.load(plan, position);
  for (int i = 0; i < plan.size(); ++i)
    visits[i] =
        i == 0 && plan[i].occurrence == oldOccurrence && !oldVisit.isEmpty()
            ? oldVisit
            : QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (play && !plan.isEmpty())
    audio.play();
  wasPlaying = play;
  refreshQueue();
}
void MainWindow::togglePlay() {
  if (audio.playing()) {
    audio.pause();
    wasPlaying = false;
  } else if (queue.current < 0) {
    if (queue.entries.isEmpty())
      playSelection();
    else
      startQueue(queue.advance());
  } else if (audio.decodingFinished() && audio.bufferedFrames() == 0) {
    startQueue(queue.current);
  } else {
    stopBoundary = false;
    audio.stopAfter(-1);
    audio.play();
    wasPlaying = true;
  }
}
void MainWindow::next(bool manual) {
  flushEvents();
  int item = audio.currentItem();
  if (manual && item >= 0 && item < plan.size())
    db.recordVisit(visits[item], plan[item].track.id, 0, audio.position(), true,
                   false);
  if (item >= 0 && item < plan.size()) {
    auto key = plan[item].occurrence;
    for (int i = 0; i < queue.entries.size(); ++i)
      if (queue.entries[i].occurrence == key) {
        queue.current = i;
        break;
      }
  }
  int n = queue.advance(manual);
  if (n < 0) {
    audio.pause();
    wasPlaying = false;
  } else
    startQueue(n);
}
void MainWindow::previous() {
  if (audio.position() > 3)
    audio.seek(0);
  else
    startQueue(queue.previous());
}
void MainWindow::flushEvents(bool force) {
  bool paused = db.setting("historyPaused", false).toBool();
  for (auto e : audio.events())
    if (e.item >= 0 && e.item < plan.size() && !paused) {
      visitSeconds[e.item] += e.listened;
      auto &pending = pendingHistory[e.item];
      pending.item = e.item;
      pending.listened += e.listened;
      pending.position = e.position;
      pending.ended = pending.ended || e.ended;
    }
  if (paused) {
    pendingHistory.clear();
    return;
  }
  auto keys = pendingHistory.keys();
  for (int i : keys) {
    auto e = pendingHistory[i];
    if (force || e.ended || e.listened >= 1) {
      db.recordVisit(visits[i], plan[i].track.id, e.listened, e.position, false,
                     e.ended);
      model->invalidate(plan[i].track.id);
      if (playlistId && db.playlist(playlistId).smart)
        filterTimer.start();
      pendingHistory.remove(i);
    }
  }
}
void MainWindow::tick() {
  audio.checkDevice();
  guarded([&] {
    flushEvents(false);
    auto error = audio.takeError();
    if (!error.isEmpty()) {
      status->setText(error);
      if (plan.size() == 1)
        pendingFailedTrack = true;
    }
    if (audio.position() > .1)
      failedOccurrences.clear();
    if (pendingFailedTrack && audio.decodingFinished() && !audio.playing() &&
        audio.position() < .1 && !plan.isEmpty()) {
      pendingFailedTrack = false;
      failedOccurrences.insert(plan[0].occurrence);
      for (int candidate = 0; candidate < queue.entries.size(); ++candidate)
        if (!failedOccurrences.contains(queue.entries[candidate].occurrence)) {
          startQueue(candidate);
          break;
        }
    }
    int item = audio.currentItem();
    if (item >= 0 && item < plan.size()) {
      auto &t = plan[item].track;
      now->setText(t.title + (t.artist.isEmpty() ? "" : "  ·  " + t.artist) +
                   (t.id == 0 ? "  ·  One-time playback" : "") +
                   (normalization == 2 && !t.albumGain &&
                            !albumLevels.contains(t.releaseKey)
                        ? " · Album analysis incomplete; track fallback"
                        : ""));
      clock->setText(timeText(audio.position()) + " / " + timeText(t.duration));
      if (!seek->isSliderDown())
        seek->setValue(
            t.duration > 0 ? int(audio.position() * 10000 / t.duration) : 0);
      if (item != observedItem) {
        observedItem = item;
        updateCover();
        for (int i = 0; i < queue.entries.size(); ++i)
          if (queue.entries[i].occurrence == plan[item].occurrence) {
            queue.start(i);
            break;
          }
        refreshQueue();
      }
    }
    playButton->setText(audio.playing() ? "Pause" : "Play");
    if (wasPlaying && !audio.playing()) {
      wasPlaying = false;
      if (!stopBoundary && !audio.deviceLost() && item == plan.size() - 1 &&
          item >= 0 && audio.position() > 0.1 &&
          (queue.repeat != Repeat::Off || queue.mode == Shuffle::Random))
        next(false);
    }
    if (sleepSeconds > 0 && sleepClock.elapsed() / 1000.0 >= sleepSeconds) {
      audio.pause();
      wasPlaying = false;
      sleepSeconds = 0;
      status->setText("Sleep timer finished.");
    }
    static int ticks = 0;
    if (ticks % 1200 == 1199 && playlistId && db.playlist(playlistId).smart)
      filter();
    if (++ticks % 100 == 0 && !db.readOnly()) {
      if (!db.setting("historyPaused", false).toBool())
        db.setSetting("automaticSession", sessionState());
      int days = db.setting("backupDays", 0).toInt();
      qint64 last = db.setting("lastBackup", 0).toInteger(),
             now = QDateTime::currentSecsSinceEpoch();
      if (days > 0 && now - last >= qint64(days) * 86400) {
        auto path = db.profilePath() + "/scheduled-backups";
        QDir().mkpath(path);
        db.backup(path + "/" + QString::number(now) + ".gene-backup");
        db.setSetting("lastBackup", now);
        QDir dir(path);
        auto files = dir.entryList({"*.gene-backup"}, QDir::Files, QDir::Name);
        int keep = db.setting("backupKeep", 10).toInt();
        while (files.size() > keep)
          QFile::remove(dir.filePath(files.takeFirst()));
      }
    }
  });
}
void MainWindow::refreshQueue() {
  QSignalBlocker block(queueList->model());
  queueList->clear();
  for (int i = 0; i < queue.entries.size(); ++i)
    queueList->addItem((i == queue.current ? "▶  " : "") +
                       queue.entries[i].track.title +
                       (queue.entries[i].track.id == 0 ? " (one-time)" : ""));
  shuffle->blockSignals(true);
  shuffle->setCurrentIndex(int(queue.mode));
  shuffle->blockSignals(false);
  repeat->blockSignals(true);
  repeat->setCurrentIndex(int(queue.repeat));
  repeat->blockSignals(false);
}
QJsonObject MainWindow::sessionState() const {
  auto state = queue.save(audio.position());
  int item = audio.currentItem();
  if (item >= 0 && item < plan.size() && plan[item].track.id > 0)
    state["visit"] = visits.value(item);
  return state;
}
void MainWindow::saveSession() {
  if (queue.omitted())
    Dialogs::message(
        this, "One-time Files Omitted",
        QString("%1 one-time files and their positions will be omitted.")
            .arg(queue.omitted()));
  auto n = Dialogs::name(this, "Save Paused Session");
  if (n)
    db.saveSession(*n, sessionState());
}
void MainWindow::loadSession() {
  auto sessions = db.sessions();
  bool ok;
  auto name = QInputDialog::getItem(this, "Restore Paused Session", "Session",
                                    sessions.keys(), 0, false, &ok);
  if (ok) {
    queue.restore(sessions[name], db);
    rebuildPlan(false, sessions[name]["position"].toDouble());
    if (sessions[name].contains("visit") && !plan.isEmpty())
      visits[0] = sessions[name]["visit"].toString();
  }
}
void MainWindow::bookmarks() {
  if (audio.currentItem() < 0 || audio.currentItem() >= plan.size())
    return;
  auto t = plan[audio.currentItem()].track;
  if (t.id <= 0)
    throw Error("One-time playback cannot create a saved bookmark.");
  QString key = "bookmarks/" + QString::number(t.id);
  auto a = db.setting(key, QJsonArray()).toArray();
  QDialog d(this);
  d.setWindowTitle("Bookmarks · " + t.title);
  auto *l = new QVBoxLayout(&d);
  auto *list = new QListWidget;
  for (auto v : a) {
    auto o = v.toObject();
    list->addItem(o["name"].toString() + " · " +
                  timeText(o["position"].toDouble()));
  }
  l->addWidget(list);
  auto *b = new QPushButton("Add at Current Position");
  l->addWidget(b);
  connect(b, &QPushButton::clicked, &d, [&] {
    auto n = Dialogs::name(&d, "Bookmark Name");
    if (n) {
      a << QJsonObject{{"name", *n}, {"position", audio.position()}};
      db.setSetting(key, a);
      list->addItem(*n + " · " + timeText(audio.position()));
    }
  });
  auto *go = new QPushButton("Go to Bookmark");
  l->addWidget(go);
  connect(go, &QPushButton::clicked, &d, [&] {
    if (list->currentRow() >= 0) {
      audio.seek(a[list->currentRow()].toObject()["position"].toDouble());
      d.accept();
    }
  });
  auto *remove = new QPushButton("Remove");
  l->addWidget(remove);
  connect(remove, &QPushButton::clicked, &d, [&] {
    int r = list->currentRow();
    if (r >= 0) {
      a.removeAt(r);
      db.setSetting(key, a);
      delete list->takeItem(r);
    }
  });
  d.exec();
}
void MainWindow::timerDialog() {
  bool ok;
  auto mode = QInputDialog::getItem(this, "Sleep Timer", "Stop playback",
                                    {"After a duration", "At end of track",
                                     "At end of album", "At end of list",
                                     "Cancel timer"},
                                    0, false, &ok);
  if (!ok)
    return;
  if (mode == "After a duration") {
    double minutes = QInputDialog::getDouble(this, "Sleep Timer", "Minutes", 30,
                                             .1, 1440, 1, &ok);
    if (ok) {
      sleepSeconds = minutes * 60;
      sleepClock.restart();
    }
  } else if (mode == "Cancel timer") {
    sleepSeconds = 0;
    stopBoundary = false;
    audio.stopAfter(-1);
  } else {
    int at = audio.currentItem();
    if (mode == "At end of list")
      at = plan.size() - 1;
    if (mode == "At end of album" && at >= 0 && at < plan.size()) {
      auto key = plan[at].track.releaseKey;
      while (at + 1 < plan.size() && plan[at + 1].track.releaseKey == key)
        ++at;
    }
    stopBoundary = true;
    audio.stopAfter(at);
  }
}
void MainWindow::addDraft(const QVector<Id> &ids, bool group) {
  draftDock->show();
  if (!group) {
    for (auto id : ids) {
      auto t = db.track(id);
      auto *i = new QTreeWidgetItem(draft, {t.title + " · " + t.artist});
      i->setData(0, Qt::UserRole, id);
    }
    return;
  }
  QStringList releases;
  for (auto id : ids) {
    auto key = db.track(id).releaseKey;
    if (!releases.contains(key))
      releases << key;
  }
  for (auto key : releases) {
    Query q;
    q.where += " AND release_key=?";
    q.parameters << key;
    q.order = "json_extract(data,'$.disc'),json_extract(data,'$.track'),id";
    auto songs = db.select(q);
    if (songs.isEmpty())
      continue;
    auto *album = new QTreeWidgetItem(draft, {db.track(songs[0]).album});
    for (auto id : songs) {
      auto t = db.track(id);
      auto *i = new QTreeWidgetItem(
          album, {QString("%1.%2  %3").arg(t.disc).arg(t.track).arg(t.title)});
      i->setData(0, Qt::UserRole, id);
    }
    album->setExpanded(true);
  }
}
void MainWindow::saveDraft() {
  QVector<Id> ids;
  for (int i = 0; i < draft->topLevelItemCount(); ++i) {
    auto *x = draft->topLevelItem(i);
    if (x->childCount())
      for (int k = 0; k < x->childCount(); ++k)
        ids << x->child(k)->data(0, Qt::UserRole).toLongLong();
    else if (x->data(0, Qt::UserRole).toLongLong() > 0)
      ids << x->data(0, Qt::UserRole).toLongLong();
  }
  auto n = Dialogs::name(this, "Save Playlist Draft");
  if (n) {
    db.createPlaylist(*n, ids);
    refreshSidebar();
  }
}
void MainWindow::draftMove(int dir) {
  auto *x = draft->currentItem();
  if (!x)
    return;
  auto *p = x->parent();
  int from = p ? p->indexOfChild(x) : draft->indexOfTopLevelItem(x),
      count = p ? p->childCount() : draft->topLevelItemCount(), to = from + dir;
  if (to < 0 || to >= count)
    return;
  if (p) {
    p->takeChild(from);
    p->insertChild(to, x);
  } else {
    draft->takeTopLevelItem(from);
    draft->insertTopLevelItem(to, x);
  }
  draft->setCurrentItem(x);
}
void MainWindow::containing() {
  auto ids = selected();
  if (ids.isEmpty())
    return;
  bool ok = false;
  auto criterion = QInputDialog::getItem(
      this, "Show Containing Playlists", "Match selected",
      {"Recordings", "Credited artists", "Whole releases"}, 0, false, &ok);
  if (!ok)
    return;
  QStringList artists;
  if (criterion == "Credited artists") {
    for (auto id : ids) {
      auto t = db.track(id);
      for (auto name : t.artist.split(';', Qt::SkipEmptyParts))
        if (!artists.contains(name.trimmed()))
          artists << name.trimmed();
    }
    ids.clear();
  }
  if (criterion == "Whole releases") {
    QSet<QString> releases;
    for (auto id : ids)
      releases.insert(db.track(id).releaseKey);
    ids.clear();
    for (auto release : releases) {
      Query q;
      q.where = "removed=0 AND release_key=?";
      q.parameters = {release};
      ids += db.select(q);
    }
  }
  auto matches = findPlaylists(db, ids, artists, 1);
  QDialog d(this);
  d.setWindowTitle("Containing Playlists");
  d.resize(600, 400);
  auto *l = new QVBoxLayout(&d);
  auto *list = new QListWidget;
  for (auto m : matches)
    for (int pos : m.positions) {
      auto p = db.playlist(m.playlist);
      auto *i = new QListWidgetItem(QString("%1 · position %2%3")
                                        .arg(p.name)
                                        .arg(pos + 1)
                                        .arg(p.smart ? " · smart rules" : ""),
                                    list);
      i->setData(Qt::UserRole, m.playlist);
      i->setData(Qt::UserRole + 1, pos);
    }
  l->addWidget(list);
  connect(list, &QListWidget::itemDoubleClicked, &d, [&](auto *i) {
    playlistId = i->data(Qt::UserRole).toLongLong();
    view = "Playlist";
    search->clear();
    filter();
    table->selectRow(i->data(Qt::UserRole + 1).toInt());
    d.accept();
  });
  d.exec();
}
void MainWindow::finder() {
  auto tracks = selected();
  QDialog d(this);
  d.setWindowTitle("Find Playlists");
  d.resize(650, 500);
  auto *l = new QVBoxLayout(&d);
  l->addWidget(new QLabel(
      QString("%1 selected recordings are distinct criteria. Artist criteria "
              "match credited fields, never playlist titles.")
          .arg(QSet<Id>(tracks.begin(), tracks.end()).size())));
  auto *artists = new QLineEdit;
  artists->setPlaceholderText("Artists separated by semicolons");
  l->addWidget(artists);
  auto *mode = new QComboBox;
  mode->addItems({"All", "Any", "At least N"});
  l->addWidget(mode);
  auto *n = new QSpinBox;
  n->setRange(1, 10000);
  l->addWidget(n);
  auto *exclude = new QLineEdit;
  exclude->setPlaceholderText(
      "Excluded track IDs, separated by commas (Track Details / library IDs)");
  l->addWidget(exclude);
  auto *guests = new QCheckBox("Include guest credits");
  l->addWidget(guests);
  auto *results = new QListWidget;
  results->setSelectionMode(QAbstractItemView::ExtendedSelection);
  l->addWidget(results);
  auto *find = new QPushButton("Find Matching Lists");
  l->addWidget(find);
  connect(find, &QPushButton::clicked, &d, [&] {
    guarded([&] {
      results->clear();
      auto aa = artists->text().split(';', Qt::SkipEmptyParts);
      for (auto &s : aa)
        s = s.trimmed();
      QVector<Id> no;
      for (auto s : exclude->text().split(',', Qt::SkipEmptyParts))
        no << s.trimmed().toLongLong();
      int minimum =
          mode->currentIndex() == 0
              ? QSet<Id>(tracks.begin(), tracks.end()).size() + aa.size()
          : mode->currentIndex() == 1 ? 1
                                      : n->value();
      for (auto m :
           findPlaylists(db, tracks, aa, minimum, no, guests->isChecked())) {
        auto *i = new QListWidgetItem(db.playlist(m.playlist).name +
                                          " · matched: " + m.matched.join(", "),
                                      results);
        i->setData(Qt::UserRole, m.playlist);
      }
    });
  });
  auto *play = new QPushButton("Play Selected Lists Together");
  l->addWidget(play);
  connect(play, &QPushButton::clicked, &d, [&] {
    QVector<Id> lists;
    for (auto item : results->selectedItems())
      lists << item->data(Qt::UserRole).toLongLong();
    lists = Dialogs::orderedPlaylists(&d, db, lists);
    if (lists.isEmpty())
      return;
    QVector<Id> ids;
    for (auto id : lists)
      ids += db.resolve(id);
    queue.replace(db.tracks(ids));
    startQueue(queue.advance());
  });
  connect(results, &QListWidget::itemDoubleClicked, &d, [&](auto *i) {
    playlistId = i->data(Qt::UserRole).toLongLong();
    view = "Playlist";
    search->clear();
    filter();
    d.accept();
  });
  d.exec();
}
void MainWindow::updateAudioSettings() {
  audio.settings(dsp, normalization, fade, true, albumLevels);
}
void MainWindow::refreshAnalysisLevels(const QStringList &releases) {
  if (releases.isEmpty())
    albumLevels.clear();
  QString where = "removed=0 AND duration>0";
  QVariantList args;
  if (!releases.isEmpty()) {
    where += " AND release_key IN (SELECT value FROM json_each(?))";
    args << QString::fromUtf8(
        QJsonDocument(QJsonArray::fromStringList(releases))
            .toJson(QJsonDocument::Compact));
    for (const auto &key : releases)
      albumLevels.remove(key);
  }
  for (auto r :
       db.sql("SELECT "
              "release_key,10*log10(sum(duration*pow(10,json_extract(data,'$."
              "loudness')/10))/sum(duration)),max(json_extract(data,'$.peak')) "
              "FROM tracks WHERE " +
                  where +
                  " GROUP BY release_key HAVING "
                  "count(json_extract(data,'$.loudness'))=count(*)",
              args)) {
    double level = r[1].toDouble(), peak = r[2].toDouble();
    if (peak > 0)
      level = std::max(level, -18 + 20 * std::log10(peak / .8912509381337456));
    albumLevels[r[0].toString()] = level;
  }
  updateAudioSettings();
}
void MainWindow::equalizer() {
  QDialog d(this);
  d.setWindowTitle("Equalizer & Sound");
  d.resize(750, 420);
  auto *l = new QVBoxLayout(&d);
  auto *norm = new QComboBox;
  norm->addItems({"Normalization off", "Track normalization · −18 LUFS",
                  "Album normalization · shared release gain"});
  norm->setCurrentIndex(normalization);
  l->addWidget(norm);
  auto *cross = new QDoubleSpinBox;
  cross->setRange(0, 12);
  cross->setSuffix(" s crossfade · 0 is gapless");
  cross->setValue(fade);
  l->addWidget(cross);
  auto *bypass = new QCheckBox("Bypass equalizer");
  bypass->setChecked(dsp.bypass);
  l->addWidget(bypass);
  auto *bands = new QHBoxLayout;
  l->addLayout(bands);
  QVector<QSlider *> sliders;
  auto update = [&] {
    dsp.bypass = bypass->isChecked();
    for (int i = 0; i < 10; ++i)
      dsp.bands[i] = sliders[i]->value();
    dsp.preamp = sliders[10]->value();
    normalization = norm->currentIndex();
    fade = cross->value();
    updateAudioSettings();
  };
  for (int i = 0; i < 11; ++i) {
    auto *v = new QVBoxLayout;
    bands->addLayout(v);
    auto *s = new QSlider(Qt::Vertical);
    s->setRange(i == 10 ? -24 : -12, 12);
    s->setValue(qRound(i == 10 ? dsp.preamp : dsp.bands[i]));
    QString text = i == 10
                       ? "Preamp"
                       : QString::number(Dsp::frequencies[i], 'f',
                                         Dsp::frequencies[i] < 100 ? 1 : 0) +
                             " Hz";
    s->setAccessibleName(text);
    v->addWidget(s);
    v->addWidget(new QLabel(text));
    sliders << s;
  }
  for (auto *s : sliders)
    connect(s, &QSlider::valueChanged, &d, update);
  connect(bypass, &QCheckBox::toggled, &d, update);
  connect(norm, &QComboBox::currentIndexChanged, &d, update);
  connect(cross, &QDoubleSpinBox::valueChanged, &d, update);
  auto *presets = new QComboBox;
  auto saved = db.setting("eqPresets", QJsonObject()).toObject();
  presets->addItems(saved.keys());
  l->addWidget(presets);
  auto *row = new QHBoxLayout;
  l->addLayout(row);
  auto *flat = new QPushButton("Flat Reset");
  row->addWidget(flat);
  connect(flat, &QPushButton::clicked, &d, [&] {
    for (auto *s : sliders)
      s->setValue(0);
  });
  auto *save = new QPushButton("Save Preset…");
  row->addWidget(save);
  connect(save, &QPushButton::clicked, &d, [&] {
    auto n = Dialogs::name(&d, "Equalizer Preset");
    if (n) {
      saved[*n] = dsp.json();
      db.setSetting("eqPresets", saved);
      presets->clear();
      presets->addItems(saved.keys());
    }
  });
  auto *load = new QPushButton("Apply Preset");
  row->addWidget(load);
  connect(load, &QPushButton::clicked, &d, [&] {
    auto s = DspSettings::fromJson(saved[presets->currentText()].toObject());
    for (int i = 0; i < 10; ++i)
      sliders[i]->setValue(qRound(s.bands[i]));
    sliders[10]->setValue(qRound(s.preamp));
    bypass->setChecked(s.bypass);
    update();
  });
  d.exec();
  db.setSetting("dsp", dsp.json());
  db.setSetting("normalization", normalization);
  db.setSetting("crossfade", fade);
}
void MainWindow::analyze() {
  auto ids = selected();
  if (!ids.isEmpty())
    scheduleAnalysis(db.tracks(ids));
}
void MainWindow::scheduleAnalysis(QVector<Track> tracks) {
  if (closing)
    return;
  if (tracks.isEmpty()) {
    Query q;
    q.where += " AND json_extract(data,'$.loudness') IS NULL AND "
               "json_extract(data,'$.trackGain') IS NULL";
    tracks = db.tracks(db.select(q));
  }
  QSet<QString> queued;
  for (const auto &t : pendingAnalysis)
    queued.insert(t.path);
  for (auto t : tracks)
    if (t.id > 0 && !t.removed && !queued.contains(t.path)) {
      pendingAnalysis << t;
      queued.insert(t.path);
    }
  if (!analysisWatcher.isRunning())
    runAnalysis();
}
void MainWindow::runAnalysis() {
  if (closing || pendingAnalysis.isEmpty() || analysisWatcher.isRunning())
    return;
  auto track = pendingAnalysis.takeFirst();
  analysisCancel = false;
  analysisWatcher.setFuture(QtConcurrent::run(&analysisPool, [this, track] {
    QVector<Track> results;
    try {
      Decoder decoder(track.path, track.identity, 48000, &analysisCancel);
      auto measured = measure(decoder, &analysisCancel);
      if (measured.valid) {
        auto t = track;
        t.loudness = measured.loudness;
        t.peak = measured.peak;
        results << t;
      }
    } catch (const std::exception &e) {
      auto message = QString::fromUtf8(e.what());
      QMetaObject::invokeMethod(
          this,
          [this, message] {
            if (!closing)
              status->setText("Loudness analysis: " + message);
          },
          Qt::QueuedConnection);
    }
    return results;
  }));
}
void MainWindow::preferences() {
  QDialog d(this);
  d.setWindowTitle("Preferences");
  d.resize(700, 600);
  auto *l = new QVBoxLayout(&d);
  auto *f = new QFormLayout;
  l->addLayout(f);
  auto *theme = new QComboBox;
  theme->addItems({"System", "Light", "Dark"});
  theme->setCurrentText(db.setting("theme", "System").toString());
  f->addRow("Theme", theme);
  auto *text = new QSpinBox;
  text->setRange(9, 24);
  text->setValue(db.setting("textSize", 13).toInt());
  f->addRow("Text size", text);
  auto *height = new QSpinBox;
  height->setRange(22, 72);
  height->setValue(db.setting("rowHeight", 27).toInt());
  f->addRow("Row height", height);
  auto *device = new QComboBox;
  device->addItem("System default");
  auto availableDevices = audio.devices();
  device->addItems(availableDevices);
  int initialDevice =
      availableDevices.indexOf(db.setting("deviceName").toString()) + 1;
  device->setCurrentIndex(initialDevice);
  f->addRow("Output device (changes pause playback)", device);
  auto *start = new QComboBox;
  start->addItems({"Music", "Favorites", "Albums", "Last local session"});
  start->setCurrentText(db.setting("startup", "Music").toString());
  f->addRow("Start in", start);
  auto *days = new QSpinBox;
  days->setRange(0, 365);
  days->setSpecialValueText("Off");
  days->setValue(db.setting("backupDays", 0).toInt());
  f->addRow("Scheduled backup interval (days)", days);
  auto *keep = new QSpinBox;
  keep->setRange(1, 1000);
  keep->setValue(db.setting("backupKeep", 10).toInt());
  f->addRow("Keep scheduled copies", keep);
  l->addWidget(
      new QLabel("Manual backups are never deleted. Portable profile: launch "
                 "with --profile /absolute/path.\nMissing portable profiles "
                 "are not recreated unless --create-profile is supplied."));
  auto *shortcuts = new QTableWidget(actions.size(), 2);
  shortcuts->setHorizontalHeaderLabels({"Action", "Shortcut"});
  shortcuts->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  int row = 0;
  for (auto it = actions.begin(); it != actions.end(); ++it) {
    shortcuts->setItem(row, 0, new QTableWidgetItem(it.key()));
    shortcuts->setCellWidget(row, 1,
                             new QKeySequenceEdit(it.value()->shortcut()));
    ++row;
  }
  l->addWidget(shortcuts);
  auto *b =
      new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  l->addWidget(b);
  connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  if (d.exec() != QDialog::Accepted)
    return;
  if (audio.deviceLost() || device->currentIndex() != initialDevice) {
    audio.pause();
    wasPlaying = false;
    audio.chooseDevice(device->currentIndex() - 1);
    db.setSetting("device", device->currentIndex() - 1);
    db.setSetting("deviceName",
                  device->currentIndex() ? device->currentText() : QString());
  }
  db.setSetting("theme", theme->currentText());
  db.setSetting("textSize", text->value());
  db.setSetting("rowHeight", height->value());
  db.setSetting("startup", start->currentText());
  db.setSetting("backupDays", days->value());
  db.setSetting("backupKeep", keep->value());
  for (int i = 0; i < shortcuts->rowCount(); ++i) {
    auto name = shortcuts->item(i, 0)->text();
    auto key = static_cast<QKeySequenceEdit *>(shortcuts->cellWidget(i, 1))
                   ->keySequence();
    actions[name]->setShortcut(key);
    db.setSetting("shortcut/" + name, key.toString());
  }
  applyTheme();
}
void MainWindow::applyTheme() {
  auto font = QApplication::font();
  font.setPointSize(db.setting("textSize", 13).toInt());
  setFont(font);
  table->verticalHeader()->setDefaultSectionSize(
      db.setting("rowHeight", 27).toInt());
  QString theme = db.setting("theme", "System").toString();
  QPalette palette = QApplication::style()->standardPalette();
  if (theme == "Dark") {
    palette.setColor(QPalette::Window, QColor("#172027"));
    palette.setColor(QPalette::WindowText, QColor("#edf2ee"));
    palette.setColor(QPalette::Base, QColor("#10191f"));
    palette.setColor(QPalette::AlternateBase, QColor("#1c282f"));
    palette.setColor(QPalette::Text, QColor("#edf2ee"));
    palette.setColor(QPalette::Button, QColor("#293b42"));
    palette.setColor(QPalette::ButtonText, QColor("#edf2ee"));
    palette.setColor(QPalette::Highlight, QColor("#327867"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
  } else if (theme == "Light") {
    palette.setColor(QPalette::Window, QColor("#f4f3ee"));
    palette.setColor(QPalette::Base, QColor("#fffefa"));
    palette.setColor(QPalette::AlternateBase, QColor("#efeee8"));
    palette.setColor(QPalette::Text, QColor("#213830"));
    palette.setColor(QPalette::WindowText, QColor("#213830"));
    palette.setColor(QPalette::Highlight, QColor("#35775e"));
  }
  QApplication::setPalette(palette);
}
void MainWindow::backup() {
  auto path = QFileDialog::getSaveFileName(this, "Create New Library Backup",
                                           {}, "Gene backup (*.gene-backup)");
  if (path.isEmpty())
    return;
  if (Dialogs::confirm(this, "Private Library Backup",
                       "This includes private paths, ratings, settings, and "
                       "listening history. Music files are not included. "
                       "Create the selected new file?")) {
    db.backup(path);
    status->setText("Backup verified and saved.");
  }
}
void MainWindow::restore() {
  auto path = QFileDialog::getOpenFileName(this, "Restore Library Backup", {},
                                           "Gene backup (*.gene-backup)");
  if (path.isEmpty())
    return;
  auto info = db.inspectBackup(path);
  if (Dialogs::confirm(
          this, "Restore Preview",
          QString(
              "Restore %1 tracks, %2 playlists, and %3 history events? A "
              "rollback copy will be kept. No music folders will be scanned.")
              .arg(info["tracks"].toInt())
              .arg(info["playlists"].toInt())
              .arg(info["history"].toInt()))) {
    audio.pause();
    wasPlaying = false;
    // Nonmodal lookups may still be in flight. Cancel their callbacks before
    // a restore can replace track/job IDs with unrelated records.
    resetCoverDownloads();
    db.restore(path);
    queue.replace({});
    audio.load({});
    refresh();
    applyTheme();
    if (!db.sql("SELECT 1 FROM cover_jobs WHERE slot=2 LIMIT 1").isEmpty())
      backgroundCovers();
  }
}
void MainWindow::showVisualizer(bool ambient) {
  if (!boundary.visualAllowed())
    return;
  if (!ambient && !audio.playing()) {
    status->setText("Start local playback for a music-responsive scene, or "
                    "choose Ambient from View.");
    return;
  }
  if (visual)
    visual->close();
  visual = new Visualizer(audio, ambient, this, &db);
  connect(visual, &QObject::destroyed, this, [this] {
    if (!closing)
      table->setFocus();
  });
  visual->show();
}
void MainWindow::miniPlayer() {
  if (mini) {
    mini->show();
    mini->raise();
    return;
  }
  mini = new QDialog(this, Qt::Window);
  mini->setWindowTitle("Gene’s Jukebox · Mini-player");
  mini->resize(500, 180);
  mini->restoreGeometry(
      QByteArray::fromBase64(db.setting("miniGeometry").toString().toLatin1()));
  bool reachable = false;
  for (auto screen : QGuiApplication::screens())
    if (screen->availableGeometry().contains(mini->frameGeometry().topLeft() +
                                             QPoint(30, 20)))
      reachable = true;
  if (!reachable)
    mini->move(QGuiApplication::primaryScreen()->availableGeometry().topLeft() +
               QPoint(60, 60));
  auto *l = new QVBoxLayout(mini);
  auto *label = new QLabel;
  l->addWidget(label);
  auto *row = new QHBoxLayout;
  l->addLayout(row);
  for (auto pair : {std::pair{"Previous", "Previous"},
                    {"Play / Pause", "Play / Pause"},
                    {"Next", "Next"}}) {
    auto *b = new QPushButton(pair.first);
    row->addWidget(b);
    connect(b, &QPushButton::clicked, actions[pair.second], &QAction::trigger);
  }
  auto *s = new QSlider(Qt::Horizontal);
  s->setRange(0, 10000);
  s->setAccessibleName("Mini-player seek");
  l->addWidget(s);
  connect(s, &QSlider::sliderReleased, mini, [this, s] {
    if (audio.currentItem() >= 0 && audio.currentItem() < plan.size())
      audio.seek(plan[audio.currentItem()].track.duration * s->value() /
                 10000.0);
  });
  auto *v = new QSlider(Qt::Horizontal);
  v->setRange(0, 100);
  v->setValue(volume->value());
  v->setAccessibleName("Mini-player volume");
  l->addWidget(v);
  connect(v, &QSlider::valueChanged, volume, &QSlider::setValue);
  connect(volume, &QSlider::valueChanged, v, &QSlider::setValue);
  auto *back = new QPushButton("Return to Current Track");
  l->addWidget(back);
  connect(back, &QPushButton::clicked, mini, [this] {
    show();
    raise();
    activateWindow();
    if (audio.currentItem() >= 0 && audio.currentItem() < plan.size()) {
      int r = model->ids.indexOf(plan[audio.currentItem()].track.id);
      if (r >= 0) {
        table->selectRow(r);
        table->scrollTo(model->index(r, 0));
      }
    }
    mini->hide();
  });
  auto *t = new QTimer(mini);
  connect(t, &QTimer::timeout, mini, [this, label, s] {
    label->setText(now->text());
    if (!s->isSliderDown())
      s->setValue(seek->value());
  });
  t->start(200);
  mini->show();
}
void MainWindow::saveLayout() {
  db.setSetting("geometry", QString::fromLatin1(saveGeometry().toBase64()));
  db.setSetting("windowState", QString::fromLatin1(saveState().toBase64()));
  db.setSetting(
      "columns/" + viewKey(),
      QString::fromLatin1(table->horizontalHeader()->saveState().toBase64()));
  db.setSetting("lastView", view);
  db.setSetting("lastPlaylist", playlistId);
  db.setSetting("lastCollection", collection);
  db.setSetting("lastBrowseValue", browseValue);
  db.setSetting("lastBrowseFiltered", browseFiltered);
  db.setSetting("lastFolder", view == "Folder" ? folder->text() : QString());
  db.setSetting("sort/" + viewKey(), QJsonArray{sortColumn, int(sortOrder)});
  if (mini)
    db.setSetting("miniGeometry",
                  QString::fromLatin1(mini->saveGeometry().toBase64()));
  db.setSetting("browser", browser->isVisible());
  db.setSetting("cover", cover->isVisible());
}
void MainWindow::restoreLayout() {
  auto geometry = db.setting("geometry").toString();
  if (!geometry.isEmpty())
    restoreGeometry(QByteArray::fromBase64(geometry.toLatin1()));
  bool visible = false;
  for (auto *s : QGuiApplication::screens())
    if (s->availableGeometry().contains(frameGeometry().topLeft() +
                                        QPoint(30, 20)))
      visible = true;
  if (!visible && QGuiApplication::primaryScreen())
    move(QGuiApplication::primaryScreen()->availableGeometry().topLeft() +
         QPoint(40, 40));
  auto header = db.setting("columns/" + viewKey()).toString();
  if (!header.isEmpty())
    table->horizontalHeader()->restoreState(
        QByteArray::fromBase64(header.toLatin1()));
  auto sort = db.setting("sort/" + viewKey()).toArray();
  sortColumn = sort.isEmpty() ? -1 : sort[0].toInt(-1);
  sortOrder =
      sort.size() > 1 ? Qt::SortOrder(sort[1].toInt()) : Qt::AscendingOrder;
  table->horizontalHeader()->setSortIndicatorShown(sortColumn >= 0);
  if (sortColumn >= 0)
    table->horizontalHeader()->setSortIndicator(sortColumn, sortOrder);
  browser->setVisible(db.setting("browser", true).toBool());
  cover->setVisible(db.setting("cover", true).toBool());
}
void MainWindow::closeEvent(QCloseEvent *e) {
  if (cdRipDialog && cdRipDialog->isBusy()) {
    if (!quittingAfterRip) {
      quittingAfterRip = true;
      connect(cdRipDialog, &QObject::destroyed, this, [this] {
        QTimer::singleShot(0, this, &QWidget::close);
      });
    }
    cdRipDialog->cancelAndClose(); e->ignore(); return;
  }
  if (cdRipDialog) cdRipDialog->close();
  if (backgroundLookup)
    backgroundLookup->pause();
  for (auto dialog :
       {bulkCoverDialog, singleCoverDialog, backgroundCoverDialog})
    if (dialog)
      dialog->close();
  audio.pause();
  wasPlaying = false;
  flushEvents();
  saveLayout();
  db.setSetting("dsp", dsp.json());
  if (!db.setting("historyPaused", false).toBool())
    db.setSetting("automaticSession", sessionState());
  db.checkpoint();
  e->accept();
}
void MainWindow::dragEnterEvent(QDragEnterEvent *e) {
  if (e->mimeData()->hasUrls())
    e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent *e) {
  auto urls = e->mimeData()->urls();
  if (urls.isEmpty())
    return;
  auto url = urls.first();
  if (!url.isLocalFile())
    return;
  auto path = url.toLocalFile();
  guarded([&] {
    if (QFileInfo(path).isDir())
      scanFolder(path);
    else
      openOnce(path);
  });
  e->acceptProposedAction();
}
void MainWindow::showCdRipper(QString worker, QStringList arguments) {
  if (!cdRipDialog) cdRipDialog = new CdRipDialog(this,std::move(worker),std::move(arguments));
  cdRipDialog->show(); cdRipDialog->raise(); cdRipDialog->activateWindow();
}
void MainWindow::showAbout() {
  Dialogs::message(
      this, "About Gene’s Jukebox",
      "Gene’s Jukebox\nFree and open source · Apache License 2.0\n\nI built "
      "Gene’s Jukebox for my own music collection, and I’m happy to share it "
      "with you. It’s free and open source. I can’t guarantee technical "
      "support or future updates.\n\nI’m also working on JapaneseChess.net and "
      "Vacantide.com.\n\nQt, FFmpeg, miniaudio, SQLite, and libebur128 retain "
      "their licenses. See THIRD_PARTY_NOTICES.md in the package.");
}
} // namespace gene

namespace gene {
QString MainWindow::viewKey() const {
  return view + "/" + QString::number(playlistId) + "/" + collection;
}
void MainWindow::snapshotDraft() {
  QJsonArray a;
  for (int i = 0; i < draft->topLevelItemCount(); ++i) {
    auto x = draft->topLevelItem(i);
    QJsonArray children;
    for (int k = 0; k < x->childCount(); ++k)
      children << x->child(k)->data(0, Qt::UserRole).toLongLong();
    a << QJsonObject{{"title", x->text(0)},
                     {"id", x->data(0, Qt::UserRole).toLongLong()},
                     {"children", children}};
  }
  draft->setProperty("undo", a.toVariantList());
}
bool MainWindow::eventFilter(QObject *target, QEvent *event) {
  if (target == sidebar && (event->type() == QEvent::KeyPress ||
                            event->type() == QEvent::ShortcutOverride)) {
    auto key = static_cast<QKeyEvent *>(event);
    if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
      if (event->type() == QEvent::KeyPress && sidebar->currentItem())
        guarded([&] { selectView(sidebar->currentItem()); });
      event->accept();
      return true;
    }
  }
  if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove &&
      event->type() != QEvent::Drop)
    return false;
  bool targetTable = target == table->viewport(),
       targetSidebar = target == sidebar->viewport(),
       targetDraft = target == draft->viewport();
  if (!(targetTable || targetSidebar || targetDraft))
    return QMainWindow::eventFilter(target, event);
  if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove &&
      event->type() != QEvent::Drop)
    return false;
  auto drop = static_cast<QDropEvent *>(event);
  if (targetDraft && drop->source() == draft) {
    if (event->type() == QEvent::Drop)
      snapshotDraft();
    return false;
  }
  if (!drop->mimeData()->hasFormat("application/x-gene-track-ids"))
    return false;
  if (event->type() != QEvent::Drop) {
    drop->acceptProposedAction();
    return true;
  }
  guarded([&] {
    QVector<Id> ids =
        jsonIds(QJsonDocument::fromJson(
                    drop->mimeData()->data("application/x-gene-track-ids"))
                    .array());
    if (targetSidebar) {
      auto item = sidebar->itemAt(drop->position().toPoint());
      if (!item || item->data(0, Qt::UserRole).toString() != "Playlist")
        throw Error("Drop onto an unlocked regular playlist.");
      auto p = db.playlist(item->data(0, Qt::UserRole + 1).toLongLong());
      if (p.smart || p.locked)
        throw Error("This playlist is smart or locked. Edit its rules or "
                    "unlock it explicitly.");
      bool duplicates = false;
      for (auto id : ids)
        if (p.tracks.contains(id))
          duplicates = true;
      bool skip = true;
      if (duplicates) {
        QMessageBox box(QMessageBox::Question, "Repeated tracks",
                        "Some selected tracks already appear in this list.",
                        QMessageBox::Cancel, this);
        auto existing = box.addButton("Skip Existing", QMessageBox::AcceptRole);
        auto again = box.addButton("Add Again", QMessageBox::ActionRole);
        box.exec();
        if (box.clickedButton() != existing && box.clickedButton() != again)
          return;
        skip = box.clickedButton() == existing;
      }
      db.bulkMembership({p.id}, ids, true, skip);
      refresh();
    } else if (targetDraft) {
      snapshotDraft();
      auto item = draft->itemAt(drop->position().toPoint());
      int row = item ? draft->indexOfTopLevelItem(
                           item->parent() ? item->parent() : item)
                     : draft->topLevelItemCount();
      int old = draft->topLevelItemCount();
      addDraft(ids);
      QVector<QTreeWidgetItem *> added;
      while (draft->topLevelItemCount() > old)
        added << draft->takeTopLevelItem(old);
      for (auto x : added)
        draft->insertTopLevelItem(row++, x);
      draftDock->show();
    } else {
      if (!playlistId || drop->source() != table)
        throw Error("To add tracks, drop them onto a playlist in the sidebar "
                    "or the draft.");
      auto p = db.playlist(playlistId);
      if (p.smart || p.tracks != model->ids)
        throw Error("Use Restore Saved Track Order before moving playlist "
                    "occurrences.");
      QVector<int> rows;
      for (auto value : QJsonDocument::fromJson(
                            drop->mimeData()->data("application/x-gene-rows"))
                            .array())
        rows << value.toInt();
      std::sort(rows.begin(), rows.end());
      auto index = table->indexAt(drop->position().toPoint());
      int destination = index.isValid() ? index.row() : p.tracks.size();
      QVector<Id> moving;
      for (int row : rows)
        moving << p.tracks.at(row);
      int before = 0;
      for (int row : rows)
        if (row < destination)
          ++before;
      for (auto it = rows.crbegin(); it != rows.crend(); ++it)
        p.tracks.removeAt(*it);
      destination -= before;
      for (auto id : moving)
        p.tracks.insert(destination++, id);
      db.editPlaylist(p);
      filter();
    }
    drop->acceptProposedAction();
  });
  return true;
}
} // namespace gene
