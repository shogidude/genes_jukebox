// SPDX-License-Identifier: Apache-2.0
#include "coverdialog.h"
namespace gene {
namespace {
void showCover(QLabel *label, const QByteArray &bytes) {
  QPixmap p;
  p.loadFromData(bytes);
  if (p.isNull()) {
    label->clear();
    label->setText("No cover");
  } else
    label->setPixmap(
        p.scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
} // namespace
CoverDialog::CoverDialog(Library &d, QVector<Id> selected, QVector<Id> view,
                         bool bulk, QWidget *p, CoverHttp::Transport transport,
                         CoverLookup *background)
    : QDialog(p), db(d),
      ownedService(background ? nullptr
                              : std::make_unique<CoverLookup>(
                                    d, this, std::move(transport), !bulk)),
      service(background ? *background : *ownedService),
      selectedTracks(std::move(selected)), viewTracks(std::move(view)),
      bulkMode(bulk), backgroundMode(background != nullptr) {
  setWindowTitle(backgroundMode ? "Background Cover Downloads"
                 : bulk         ? "Find Missing Covers"
                                : "Change Album Cover");
  setObjectName("coverDialog");
  resize(960, 720);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(6);
  auto *privacy = new QLabel(
      "Search sends album and artist metadata to MusicBrainz and downloads "
      "images from Cover Art Archive / Internet Archive. Audio and file paths "
      "stay local. Chosen covers are saved privately for offline use.");
  if (backgroundMode)
    privacy->setText(
        privacy->text() +
        " Clear matches are saved automatically to missing covers. "
        "Uncertain matches need review. Closing this window keeps "
        "downloads running; Pause stops them.");
  privacy->setWordWrap(true);
  layout->addWidget(privacy);
  auto *controls = new QHBoxLayout;
  scope = new QComboBox;
  scope->setObjectName("coverScope");
  scope->addItems({"Selected albums", "Current view", "Entire library"});
  scope->setCurrentIndex(selectedTracks.isEmpty() ? 1 : 0);
  controls->addWidget(scope);
  auto *prepareButton = new QPushButton("Prepare Missing Albums");
  prepareButton->setObjectName("prepareCovers");
  controls->addWidget(prepareButton);
  controls->addStretch();
  layout->addLayout(controls);
  scope->setVisible(bulk && !backgroundMode);
  prepareButton->setVisible(bulk && !backgroundMode);
  connect(prepareButton, &QPushButton::clicked, this,
          [this] { guarded([&] { prepare(); }); });
  rows = new QTreeWidget;
  rows->setObjectName("coverResults");
  rows->setAccessibleName("Cover lookup results");
  rows->setRootIsDecorated(false);
  rows->setHeaderLabels({"Apply / Album", "Artist", "Status"});
  rows->setSelectionMode(QAbstractItemView::SingleSelection);
  rows->setMinimumHeight(110);
  rows->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  rows->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  rows->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  layout->addWidget(rows, 1);
  connect(rows, &QTreeWidget::currentItemChanged, this, [this] { preview(); });
  connect(rows, &QTreeWidget::itemChanged, this,
          [this](QTreeWidgetItem *item, int column) {
            if (!updating && column == 0)
              guarded([&] {
                service.check(item->data(0, Qt::UserRole).toLongLong(),
                              item->checkState(0) == Qt::Checked);
              });
          });
  auto *previewRow = new QHBoxLayout;
  for (auto title : {"Current cover", "Candidate"}) {
    auto *box = new QVBoxLayout;
    auto *caption = new QLabel(title);
    caption->setAlignment(Qt::AlignCenter);
    box->addWidget(caption);
    auto *image = new QLabel;
    image->setFixedSize(168, 168);
    image->setAlignment(Qt::AlignCenter);
    box->addWidget(image, 0, Qt::AlignHCenter);
    previewRow->addLayout(box);
    if (QString(title) == "Current cover")
      currentPreview = image;
    else
      candidatePreview = image;
  }
  currentPreview->setObjectName("currentCoverPreview");
  candidatePreview->setObjectName("candidateCoverPreview");
  details = new QLabel;
  details->setObjectName("coverDetails");
  details->setTextFormat(Qt::PlainText);
  details->setWordWrap(true);
  details->setTextInteractionFlags(Qt::TextSelectableByMouse);
  auto *detailScroll = new QScrollArea;
  detailScroll->setWidgetResizable(true);
  detailScroll->setFrameShape(QFrame::NoFrame);
  detailScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  detailScroll->setMinimumWidth(180);
  detailScroll->setWidget(details);
  details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  previewRow->addWidget(detailScroll, 1);
  layout->addLayout(previewRow);
  auto *searchRow = new QHBoxLayout;
  album = new QLineEdit;
  artist = new QLineEdit;
  album->setObjectName("coverAlbumQuery");
  artist->setObjectName("coverArtistQuery");
  album->setPlaceholderText("Album title");
  artist->setPlaceholderText("Album artist");
  album->setAccessibleName("Album title to search");
  artist->setAccessibleName("Album artist to search");
  searchRow->addWidget(album);
  searchRow->addWidget(artist);
  auto *search = new QPushButton("Search Again");
  search->setObjectName("searchCover");
  searchRow->addWidget(search);
  layout->addLayout(searchRow);
  connect(search, &QPushButton::clicked, this, [this] {
    if (currentId())
      guarded(
          [&] { service.retry(currentId(), album->text(), artist->text()); });
  });
  candidates = new QComboBox;
  candidates->setObjectName("coverCandidates");
  candidates->setSizeAdjustPolicy(
      QComboBox::AdjustToMinimumContentsLengthWithIcon);
  candidates->setMinimumContentsLength(20);
  candidates->setAccessibleName("Remote release candidates");
  auto *choiceRow = new QHBoxLayout;
  choiceRow->addWidget(candidates, 1);
  downloadButton = new QPushButton("Preview This Choice");
  downloadButton->setObjectName("previewCoverChoice");
  choiceRow->addWidget(downloadButton);
  layout->addLayout(choiceRow);
  connect(downloadButton, &QPushButton::clicked, this, [this] {
    if (currentId() && candidates->currentIndex() >= 0)
      guarded([&] { service.choose(currentId(), candidates->currentIndex()); });
  });
  auto *localRow = new QHBoxLayout;
  auto *local = new QPushButton("Choose Local Image…");
  local->setObjectName("chooseLocalCover");
  localRow->addWidget(local);
  connect(local, &QPushButton::clicked, this, [this] {
    if (!currentId())
      return;
    auto file = QFileDialog::getOpenFileName(
        this, "Choose Album Cover", {}, "Images (*.jpg *.jpeg *.png *.bmp)");
    if (!file.isEmpty())
      guarded([&] { stageLocal(file); });
  });
  auto *restore = new QPushButton("Restore Embedded Cover");
  restore->setObjectName("restoreEmbeddedCover");
  restore->setVisible(!bulk);
  localRow->addWidget(restore);
  connect(restore, &QPushButton::clicked, this, [this] {
    if (!currentId())
      return;
    guarded([&] {
      service.pause();
      auto o = service.job(currentId());
      db.changeCovers({{jsonIds(o["tracks"].toArray()), {}, {}, false}});
      emit coversChanged();
      preview();
    });
  });
  auto *undo = new QPushButton("Undo Cover Change");
  undo->setObjectName("undoCoverChange");
  localRow->addWidget(undo);
  connect(undo, &QPushButton::clicked, this, [this] {
    guarded([&] {
      if (db.canUndo() && db.undoLabel() == "Change album covers") {
        db.undo();
        emit coversChanged();
        preview();
      }
    });
  });
  localRow->addStretch();
  layout->addLayout(localRow);
  progress = new QLabel;
  progress->setObjectName("coverProgress");
  progress->setWordWrap(true);
  layout->addWidget(progress);
  auto *buttons = new QHBoxLayout;
  startButton = new QPushButton("Start / Resume");
  startButton->setObjectName("startCovers");
  pauseButton = new QPushButton("Pause");
  pauseButton->setObjectName("pauseCovers");
  auto *cancel = new QPushButton("Cancel Lookup");
  cancel->setObjectName("cancelCovers");
  auto *retry = new QPushButton("Retry Unmatched");
  retry->setObjectName("retryCovers");
  applyButton = new QPushButton("Apply Selected");
  applyButton->setObjectName("applyCovers");
  auto *close = new QPushButton("Close");
  close->setObjectName("closeCovers");
  for (auto *button :
       {startButton, pauseButton, cancel, retry, applyButton, close}) {
    button->setAutoDefault(false);
    buttons->addWidget(button);
  }
  layout->addLayout(buttons);
  connect(startButton, &QPushButton::clicked, this,
          [this] { guarded([&] { service.start(); }); });
  connect(pauseButton, &QPushButton::clicked, this,
          [this] { service.pause(); });
  connect(cancel, &QPushButton::clicked, this, [this] { service.cancel(); });
  connect(retry, &QPushButton::clicked, this,
          [this] { guarded([&] { service.retryUnmatched(); }); });
  connect(applyButton, &QPushButton::clicked, this, [this] {
    guarded([&] {
      service.applyChecked();
      emit coversChanged();
      preview();
    });
  });
  connect(close, &QPushButton::clicked, this, &QDialog::accept);
  connect(&service, &CoverLookup::changed, this, &CoverDialog::refresh);
  if (!bulk && !backgroundMode)
    service.replaceJobs(coverAlbums(db, selectedTracks, false), false);
  refresh();
}
void CoverDialog::guarded(const std::function<void()> &f) {
  try {
    f();
  } catch (const std::exception &e) {
    QMessageBox::warning(this, "Album Covers", QString::fromUtf8(e.what()));
  }
}
void CoverDialog::prepare() {
  if (!service.jobIds().isEmpty() &&
      QMessageBox::question(this, "Prepare New Lookup",
                            "Replace the saved lookup results? Applied covers "
                            "stay in your library.") != QMessageBox::Yes)
    return;
  auto ids = scope->currentIndex() == 0   ? selectedTracks
             : scope->currentIndex() == 1 ? viewTracks
                                          : db.select();
  service.replaceJobs(coverAlbums(db, ids, true), true);
}
Id CoverDialog::currentId() const {
  return rows->currentItem()
             ? rows->currentItem()->data(0, Qt::UserRole).toLongLong()
             : 0;
}
void CoverDialog::refresh(Id changedId) {
  if (updating)
    return;
  updating = true;
  QSignalBlocker block(rows);
  auto selected = currentId();
  auto ids = changedId ? QVector<Id>{changedId} : service.jobIds();
  auto obsolete = changedId ? QHash<Id, QTreeWidgetItem *>{} : rowItems;
  for (auto id : ids) {
    auto o = service.job(id);
    auto *item = rowItems.value(id);
    obsolete.remove(id);
    if (!item) {
      item = new QTreeWidgetItem(rows);
      item->setData(0, Qt::UserRole, id);
      rowItems[id] = item;
    }
    item->setText(0, o["album"].toString().isEmpty() ? "Unknown album"
                                                     : o["album"].toString());
    item->setText(1, o["artist"].toString());
    auto state = o["state"].toString();
    item->setText(2, state == "Ready"
                         ? (o["loaded"].toObject()["confident"].toBool()
                                ? "Ready · clear match"
                                : "Ready · review choice")
                         : state);
    item->setToolTip(2, o["error"].toString());
    item->setFlags(
        Qt::ItemIsEnabled | Qt::ItemIsSelectable |
        (state == "Ready" ? Qt::ItemIsUserCheckable : Qt::NoItemFlags));
    item->setCheckState(0, o["checked"].toBool() ? Qt::Checked : Qt::Unchecked);
    if (o["checked"].toBool() && state == "Ready")
      checkedItems.insert(id);
    else
      checkedItems.remove(id);
    if (id == selected)
      rows->setCurrentItem(item);
  }
  for (auto it = obsolete.begin(); it != obsolete.end(); ++it) {
    rowItems.remove(it.key());
    checkedItems.remove(it.key());
    delete it.value();
  }
  if (!rows->currentItem() && rows->topLevelItemCount())
    rows->setCurrentItem(rows->topLevelItem(0));
  progress->setText(service.progress());
  startButton->setEnabled(!service.running() && !rowItems.isEmpty());
  pauseButton->setEnabled(service.running());
  applyButton->setEnabled(!checkedItems.isEmpty() && !service.running());
  updating = false;
  if (!changedId || changedId == currentId())
    preview();
}
void CoverDialog::preview() {
  auto id = currentId();
  auto o = service.job(id);
  auto tracks = jsonIds(o["tracks"].toArray());
  QByteArray current;
  for (auto track : tracks) {
    if (db.hasCover(track)) {
      current = db.coverImage(track);
      break;
    }
  }
  showCover(currentPreview, current);
  auto data = db.sql("SELECT image FROM cover_jobs WHERE id=?", {id});
  showCover(candidatePreview, data.value(0).value(0).toByteArray());
  auto c = o["loaded"].toObject();
  QString text;
  if (tracks.size() > 1)
    text += "Current preview shows the first existing cover in this album.\n";
  QImage currentImage;
  currentImage.loadFromData(current);
  if (!currentImage.isNull())
    text += QString("Current: %1 × %2 pixels\n")
                .arg(currentImage.width())
                .arg(currentImage.height());
  if (!c.isEmpty())
    text += QString("%1\n%2 × %3 pixels\n%4 · %5\n%6 %7\n%8")
                .arg(c["provider"].toString())
                .arg(c["width"].toInt())
                .arg(c["height"].toInt())
                .arg(c["title"].toString(), c["artist"].toString(),
                     c["date"].toString(), c["edition"].toString(),
                     c["source"].toString());
  text += "\n" + o["error"].toString();
  if (c["provider"].toString().startsWith("MusicBrainz"))
    text += "\nCover images retain their owners’ rights.";
  if (!o.isEmpty())
    text += QString("\n%1 tracks · %2")
                .arg(tracks.size())
                .arg(o["onlyMissing"].toBool()
                         ? "Only missing covers will change"
                         : "Apply replaces covers for this album");
  details->setText(text.trimmed());
  // Keep in-progress text edits while background results arrive.
  if (!album->hasFocus())
    album->setText(o.value("queryAlbum").toString(o["album"].toString()));
  if (!artist->hasFocus())
    artist->setText(o.value("queryArtist").toString(o["artist"].toString()));
  QSignalBlocker block(candidates);
  auto old = candidates->currentData().toString();
  candidates->clear();
  for (auto v : o["candidates"].toArray()) {
    auto r = v.toObject();
    candidates->addItem(
        QString("%1 — %2 · %3 · %4 · %5 tracks%6")
            .arg(r["title"].toString(), r["artist"].toString(),
                 r["date"].toString(), r["edition"].toString())
            .arg(r["tracks"].toInt())
            .arg(r["unavailable"].toBool() ? " · no front cover" : ""),
        r["id"].toString());
  }
  int index = candidates->findData(old);
  candidates->setCurrentIndex(index >= 0 ? index : o["choice"].toInt());
  downloadButton->setEnabled(candidates->count() > 0 && !service.running());
  findChild<QPushButton *>("searchCover")->setEnabled(id != 0);
  findChild<QPushButton *>("chooseLocalCover")->setEnabled(id != 0);
  bool overrides = false;
  for (auto track : tracks)
    overrides |= !db.coverSource(track).isEmpty();
  findChild<QPushButton *>("restoreEmbeddedCover")->setEnabled(overrides);
  findChild<QPushButton *>("undoCoverChange")
      ->setEnabled(db.canUndo() && db.undoLabel() == "Change album covers");
}
void CoverDialog::stageLocal(const QString &file) {
  if (currentId())
    service.local(currentId(), readLocalCover(file));
}
void CoverDialog::done(int result) {
  if (!backgroundMode)
    service.pause();
  QDialog::done(result);
}
} // namespace gene
