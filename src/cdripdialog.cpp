// SPDX-License-Identifier: Apache-2.0
#include "cdripdialog.h"

namespace gene {
CdRipDialog::CdRipDialog(QWidget *parent, QString worker, QStringList args)
    : QDialog(parent), program(std::move(worker)), arguments(std::move(args)) {
  setWindowTitle("Rip Audio CD"); setObjectName("cdRipDialog"); setModal(false);
  setAttribute(Qt::WA_DeleteOnClose); resize(1020,660); setMinimumSize(720,550);
  if (program.isEmpty()) {
    program = QCoreApplication::applicationDirPath()+"/gene-cd-worker";
#ifdef Q_OS_MACOS
    if (!QFileInfo::exists(program)) program = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../../../gene-cd-worker");
#endif
  }
  auto *layout = new QVBoxLayout(this);
  auto *intro = new QLabel("Copy selected audio CD tracks to new MP3 or Ogg Vorbis files. You can keep listening to music while ripping.");
  intro->setWordWrap(true); layout->addWidget(intro);
  auto *driveRow = new QHBoxLayout;
  drive = new QComboBox; drive->setObjectName("cdDrive"); drive->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  refresh = new QPushButton("Refresh Drives"); refresh->setObjectName("cdRefresh");
  readCd = new QPushButton("Read CD"); readCd->setObjectName("cdRead");
  eject = new QPushButton("Eject"); eject->setObjectName("cdEject");
  driveRow->addWidget(new QLabel("Drive:")); driveRow->addWidget(drive); driveRow->addWidget(refresh); driveRow->addWidget(readCd); driveRow->addWidget(eject);
  layout->addLayout(driveRow);
  auto *metadata = new QGridLayout;
  album = new QLineEdit; album->setObjectName("cdAlbum"); album->setMaxLength(512);
  artist = new QLineEdit; artist->setObjectName("cdArtist"); artist->setMaxLength(512);
  genre = new QLineEdit; genre->setObjectName("cdGenre"); genre->setMaxLength(512);
  year = new QSpinBox; year->setObjectName("cdYear"); year->setRange(0,9999); year->setSpecialValueText("Not set");
  metadata->addWidget(new QLabel("Album:"),0,0); metadata->addWidget(album,0,1);
  metadata->addWidget(new QLabel("Album artist:"),0,2); metadata->addWidget(artist,0,3);
  metadata->addWidget(new QLabel("Genre:"),1,0); metadata->addWidget(genre,1,1);
  metadata->addWidget(new QLabel("Year:"),1,2); metadata->addWidget(year,1,3);
  layout->addLayout(metadata);
  auto *hint = new QLabel("Edit album and track names below. Metadata stays offline. Existing files are never replaced.");
  hint->setWordWrap(true); layout->addWidget(hint);
  tracks = new QTableWidget(0,6); tracks->setObjectName("cdTracks");
  tracks->setHorizontalHeaderLabels({"Track","Title","Artist","Length","Output file","Status"});
  tracks->verticalHeader()->hide(); tracks->setSelectionBehavior(QAbstractItemView::SelectRows);
  tracks->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
  tracks->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
  tracks->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
  tracks->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);
  tracks->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Stretch);
  tracks->horizontalHeader()->setSectionResizeMode(5,QHeaderView::ResizeToContents);
  layout->addWidget(tracks,1);
  auto *selection = new QHBoxLayout;
  all = new QPushButton("Select All Audio"); none = new QPushButton("Select None");
  all->setObjectName("cdSelectAll"); none->setObjectName("cdSelectNone");
  selection->addWidget(all); selection->addWidget(none); selection->addStretch();
  format = new QComboBox; format->setObjectName("cdFormat"); format->addItem("MP3","mp3"); format->addItem("Ogg Vorbis","ogg");
  quality = new QComboBox; quality->setObjectName("cdQuality"); quality->addItems({"Very high","High","Standard","Compact"}); quality->setCurrentIndex(1);
  selection->addWidget(new QLabel("Format:")); selection->addWidget(format); selection->addWidget(new QLabel("Quality:")); selection->addWidget(quality);
  layout->addLayout(selection);
  auto *destination = new QHBoxLayout;
  folder = new QLineEdit; folder->setObjectName("cdFolder"); folder->setReadOnly(true); folder->setPlaceholderText("Choose an output folder…");
  browse = new QPushButton("Choose Folder…"); browse->setObjectName("cdBrowse");
  destination->addWidget(new QLabel("Save to:")); destination->addWidget(folder,1); destination->addWidget(browse);
  layout->addLayout(destination);
  progress = new QProgressBar; progress->setObjectName("cdProgress"); progress->setRange(0,100); progress->setValue(0); layout->addWidget(progress);
  status = new QLabel; status->setObjectName("cdStatus"); status->setWordWrap(true); status->setTextInteractionFlags(Qt::TextSelectableByMouse); layout->addWidget(status);
  auto *buttons = new QHBoxLayout;
  openFolder = new QPushButton("Open Output Folder"); openFolder->setObjectName("cdOpenFolder");
  rip = new QPushButton("Rip Selected"); rip->setObjectName("cdRip"); rip->setDefault(true);
  cancel = new QPushButton("Cancel"); cancel->setObjectName("cdCancel");
  auto *close = new QPushButton("Close"); close->setObjectName("cdClose");
  buttons->addWidget(openFolder); buttons->addStretch(); buttons->addWidget(rip); buttons->addWidget(cancel); buttons->addWidget(close); layout->addLayout(buttons);
  for (auto *button : findChildren<QPushButton *>()) if (button != rip) button->setAutoDefault(false);
  connect(close,&QPushButton::clicked,this,&QDialog::close);
  connect(cancel,&QPushButton::clicked,this,&CdRipDialog::stop);
  connect(refresh,&QPushButton::clicked,this,[this]{ disc={}; tracks->setRowCount(0); start({{"operation","drives"}}); });
  connect(readCd,&QPushButton::clicked,this,[this]{ start({{"operation","probe"},{"drive",drive->currentData().toString()}}); });
  connect(eject,&QPushButton::clicked,this,[this]{ start({{"operation","eject"},{"drive",drive->currentData().toString()}}); });
  connect(drive,&QComboBox::currentIndexChanged,this,[this]{ disc={}; tracks->setRowCount(0); controls(); });
  connect(browse,&QPushButton::clicked,this,[this]{
    auto path = QFileDialog::getExistingDirectory(this,"Choose a folder for new ripped tracks",folder->text());
    if (!path.isEmpty()) folder->setText(QFileInfo(path).canonicalFilePath());
    controls();
  });
  connect(openFolder,&QPushButton::clicked,this,[this]{ if (!folder->text().isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(folder->text())); });
  connect(rip,&QPushButton::clicked,this,&CdRipDialog::ripSelected);
  connect(folder,&QLineEdit::textChanged,this,[this]{controls();});
  connect(all,&QPushButton::clicked,this,[this]{ for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->flags()&Qt::ItemIsUserCheckable) tracks->item(r,0)->setCheckState(Qt::Checked); });
  connect(none,&QPushButton::clicked,this,[this]{ for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->flags()&Qt::ItemIsUserCheckable) tracks->item(r,0)->setCheckState(Qt::Unchecked); });
  connect(format,&QComboBox::currentIndexChanged,this,&CdRipDialog::updateNames);
  connect(tracks,&QTableWidget::itemChanged,this,[this](QTableWidgetItem *item){ if(item->column()==1) updateNames(); controls(); });
  connect(artist,&QLineEdit::textChanged,this,[this](const QString &value){
    for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,2)->text().isEmpty() || tracks->item(r,2)->text()==oldArtist) tracks->item(r,2)->setText(value);
    oldArtist=value;
  });
  connect(&process,&QProcess::started,this,[this]{
    if (stopping) { process.kill(); return; }
    process.write(QJsonDocument(pending).toJson(QJsonDocument::Compact)); process.closeWriteChannel();
  });
  connect(&process,&QProcess::readyReadStandardOutput,this,&CdRipDialog::receive);
  connect(&process,&QProcess::finished,this,&CdRipDialog::finished);
  connect(&process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
    if(error==QProcess::FailedToStart) {lastError="The CD ripper could not start. Reinstall the application package."; finished(-1,QProcess::CrashExit);}
  });
  deadline.setParent(this); deadline.setSingleShot(true); deadline.setObjectName("cdDeadline");
  connect(&deadline,&QTimer::timeout,this,[this]{timedOut=true; lastError="The drive did not respond in time. Check the disc and drive, then refresh."; stop();});
  controls(); QTimer::singleShot(0,refresh,&QPushButton::click);
}
CdRipDialog::~CdRipDialog() {
  if (process.state()!=QProcess::NotRunning) { process.kill(); process.waitForFinished(2000); }
}
void CdRipDialog::start(const QJsonObject &request) {
  if(busy) return;
  operation=request["operation"].toString(); pending=request;
  if (operation=="probe" || operation=="drives") {disc={};tracks->setRowCount(0);}
  output.clear(); lastError.clear(); terminal=false; stopping=false; timedOut=false; busy=true; activeTrack=completed=0;
  status->setText(operation=="rip" ? "Starting CD ripping…" : "Checking the optical drive…");
  progress->setRange(0,operation=="rip" ? 100 : 0); progress->setValue(0);
  controls(); deadline.start(45000); process.start(program,arguments);
}
void CdRipDialog::receive() {
  output+=process.readAllStandardOutput();
  if(output.size()>128*1024) { lastError="The CD ripper returned an invalid response."; stop(); return; }
  int at;
  while((at=output.indexOf('\n'))>=0) {
    auto line=output.left(at); output.remove(0,at+1);
    QJsonParseError error; auto j=QJsonDocument::fromJson(line,&error);
    if(error.error!=QJsonParseError::NoError || !j.isObject()) {lastError="The CD ripper returned an invalid response."; stop();return;}
    deadline.start(45000); event(j.object());
  }
}
void CdRipDialog::event(const QJsonObject &j) {
  auto type=j["event"].toString();
  if(type=="error") {lastError=j["message"].toString(); return;}
  if(type=="drives") {
    QSignalBlocker block(drive); drive->clear();
    for(auto v:j["drives"].toArray()) {auto d=v.toObject();drive->addItem(d["name"].toString(),d["id"].toString());}
    status->setText(drive->count() ? "Insert an audio CD, select its drive and click Read CD." : "No optical drive connected. Connect a CD-capable drive and click Refresh Drives.");
    terminal=true;
  } else if(type=="disc") {
    try { loadDisc(j["disc"].toObject()); terminal=true; }
    catch(const std::exception &e) {lastError=QString::fromUtf8(e.what());}
  } else if(type=="ejected") {
    disc={}; tracks->setRowCount(0); status->setText("Disc ejected."); terminal=true;
  } else if(type=="progress") {
    activeTrack=j["track"].toInt(); progress->setValue(qBound(0,j["percent"].toInt(),100));
    for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->data(Qt::UserRole).toInt()==activeTrack) tracks->item(r,5)->setText("Ripping…");
    status->setText(QString("Ripping track %1 · %2 complete").arg(activeTrack).arg(completed));
  } else if(type=="completed") {
    ++completed;
    for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->data(Qt::UserRole).toInt()==j["track"].toInt()) {
      tracks->item(r,5)->setText("Saved"); tracks->item(r,0)->setCheckState(Qt::Unchecked);
    }
  } else if(type=="done") {
    terminal=true; progress->setValue(100);
    status->setText(QString("Finished: %1 track(s) saved. Use Scan Selected Folders to review and add them to your library.").arg(completed));
  }
}
void CdRipDialog::finished(int code,QProcess::ExitStatus exit) {
  if(!busy) return;
  receive(); deadline.stop();
  if (files) {
    auto saved=files->completed(); completed=int(saved.size());
    for (auto value:saved) for(int r=0;r<tracks->rowCount();++r)
      if(tracks->item(r,0)->data(Qt::UserRole).toInt()==value.toObject()["number"].toInt()) {
        tracks->item(r,5)->setText("Saved");tracks->item(r,0)->setCheckState(Qt::Unchecked);
      }
  }
  files.reset(); busy=false; progress->setRange(0,100);
  if(!lastError.isEmpty()) status->setText(lastError+QString(" %1 completed file(s) kept.").arg(completed));
  else if(stopping) status->setText(QString("Canceled. %1 completed file(s) kept; unfinished files removed.").arg(completed));
  else if(code || exit!=QProcess::NormalExit || !terminal) status->setText(QString("The CD operation stopped unexpectedly. %1 completed file(s) kept.").arg(completed));
  for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,5)->text()=="Ripping…" || tracks->item(r,5)->text()=="Waiting")
    tracks->item(r,5)->setText(stopping&&!timedOut ? "Canceled" : "Not saved");
  controls(); if(closeAfter) QTimer::singleShot(0,this,&QDialog::close);
}
void CdRipDialog::controls() {
  bool selected=false;
  for(int r=0;r<tracks->rowCount();++r) selected |= tracks->item(r,0) && tracks->item(r,0)->checkState()==Qt::Checked;
  rip->setEnabled(!busy&&!disc.isEmpty()&&selected&&!folder->text().isEmpty());
  cancel->setEnabled(busy&&!stopping); refresh->setEnabled(!busy);
  drive->setEnabled(!busy); readCd->setEnabled(!busy&&drive->count()); eject->setEnabled(!busy&&drive->count());
  for(auto *widget:QList<QWidget *>{album,artist,genre,year,tracks,format,quality,browse,all,none}) widget->setEnabled(!busy);
  openFolder->setEnabled(!folder->text().isEmpty());
}
void CdRipDialog::loadDisc(const QJsonObject &value) {
  auto parsed=CdDisc::fromJson(value); disc=parsed.json(); QSignalBlocker block(tracks);
  tracks->setRowCount(0); int supported=0;
  for(const auto &t:parsed.tracks) {
    int row=tracks->rowCount(); tracks->insertRow(row);
    auto *number=new QTableWidgetItem(QString::number(t.number)); number->setData(Qt::UserRole,t.number);
    number->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|(t.supported() ? Qt::ItemIsUserCheckable : Qt::NoItemFlags));
    if(t.supported()) {number->setCheckState(Qt::Checked);++supported;}
    tracks->setItem(row,0,number); tracks->setItem(row,1,new QTableWidgetItem(QString("Track %1").arg(t.number,2,10,QChar('0'))));
    tracks->setItem(row,2,new QTableWidgetItem(artist->text())); tracks->setItem(row,3,new QTableWidgetItem(timeText(t.sectors/75.)));
    tracks->setItem(row,4,new QTableWidgetItem);
    QString state=t.supported() ? "Ready" : (t.control&4) ? "Data track" : "Unsupported emphasis/channels";
    tracks->setItem(row,5,new QTableWidgetItem(state));
    for(int column:{3,4,5}) tracks->item(row,column)->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
  }
  updateNames(); status->setText(supported ? QString("%1 audio track(s) available. Edit names and choose an output folder.").arg(supported) : "No supported stereo audio tracks found. Insert a standard audio CD.");
}
void CdRipDialog::updateNames() {
  QSignalBlocker block(tracks);
  for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,1)&&tracks->item(r,4)) {
    if (!(tracks->item(r,0)->flags()&Qt::ItemIsUserCheckable)) {tracks->item(r,4)->setText({});continue;}
    auto name=ripFileName(tracks->item(r,0)->data(Qt::UserRole).toInt(),tracks->item(r,1)->text(),format->currentData().toString());
    tracks->item(r,4)->setText(name); tracks->item(r,4)->setToolTip(name);
  }
}
void CdRipDialog::ripSelected() {
  if(busy) return;
  try {
    QJsonArray selected;
    for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->checkState()==Qt::Checked) {
      selected.append(QJsonObject{{"number",tracks->item(r,0)->data(Qt::UserRole).toInt()},
        {"title",tracks->item(r,1)->text()},{"artist",tracks->item(r,2)->text()}});
    }
    files=std::make_unique<RipFiles>(folder->text(),selected,format->currentData().toString());
    QJsonObject request{{"operation","rip"},{"drive",drive->currentData().toString()},{"disc",disc},
      {"format",format->currentData().toString()},{"quality",quality->currentIndex()},
      {"destination",files->destination()},{"entries",files->entries()},
      {"metadata",QJsonObject{{"album",album->text()},{"albumArtist",artist->text()},
        {"genre",genre->text()},{"year",year->value() ? QString::number(year->value()) : QString()}}}};
    for(int r=0;r<tracks->rowCount();++r) if(tracks->item(r,0)->checkState()==Qt::Checked) tracks->item(r,5)->setText("Waiting");
    start(request);
  } catch(const std::exception &error) { files.reset(); status->setText(QString::fromUtf8(error.what())); controls(); }
}
void CdRipDialog::stop() {
  if(!busy || stopping) return;
  stopping=true; status->setText("Canceling… Completed tracks will be kept."); controls();
  if (process.state()==QProcess::Running) process.terminate();
  QTimer::singleShot(500,this,[this]{if(busy&&stopping) process.kill();});
}
void CdRipDialog::cancelAndClose() { closeAfter=true; if(busy) stop(); else close(); }
void CdRipDialog::closeEvent(QCloseEvent *event) {
  if(busy) {closeAfter=true;stop();event->ignore();} else event->accept();
}
} // namespace gene
