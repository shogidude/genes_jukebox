// SPDX-License-Identifier: Apache-2.0
#include "cdripdialog.h"
#include "decoder.h"
#include "mainwindow.h"
#include <QtTest>
#include <cmath>
#include <unistd.h>
using namespace gene;
namespace {
CdDisc fixtureDisc() { return {{{1,0,225,0},{2,225,225,0},{3,450,75,4}}}; }
struct State {
  int readCalls=0, discCalls=0, transient=0, failAt=-1, shortAt=-1;
  bool changed=false;
  QString mode;
};
class FixtureReader : public CdReader {
public:
  explicit FixtureReader(std::shared_ptr<State> s) : state(std::move(s)) {}
  CdDisc disc() override {
    auto d=fixtureDisc();
    if(state->changed && ++state->discCalls>2) --d.tracks[0].sectors;
    return d;
  }
  QByteArray read(int first,int count) override {
    ++state->readCalls;
    if(state->mode=="slow") QThread::msleep(35);
    if(state->mode=="hang") QThread::sleep(20);
    if(state->mode=="crash") ::_exit(7);
    if(state->transient-->0 || (state->failAt>=0 && first>=state->failAt)) throw Error("Simulated CD read error");
    if(state->shortAt>=0 && first>=state->shortAt) return QByteArray(12,0);
    if(first<0 || count<1 || first+count>450) throw Error("Reader was asked to read a data track or outside the disc.");
    QByteArray bytes(count*CdSectorBytes,0);
    for(int i=0;i<count*CdSectorFrames;++i) {
      auto at=qint64(first)*CdSectorFrames+i;
      double t=double(at)/CdRate;
      auto left=qint16(std::lround(6500*std::sin(2*M_PI*440*t)));
      auto right=qint16(std::lround(5000*std::sin(2*M_PI*660*t)));
      qToLittleEndian<qint16>(left,reinterpret_cast<uchar *>(bytes.data()+i*4));
      qToLittleEndian<qint16>(right,reinterpret_cast<uchar *>(bytes.data()+i*4+2));
    }
    return bytes;
  }
private:
  std::shared_ptr<State> state;
};
class FixtureBackend : public CdBackend {
public:
  std::shared_ptr<State> state=std::make_shared<State>();
  QVector<CdDrive> drives() override {return state->mode=="none" ? QVector<CdDrive>{} : QVector<CdDrive>{{"fixture","Fictional CD Drive"}};}
  std::unique_ptr<CdReader> open(const QString &id) override {
    if(id!="fixture") throw Error("Wrong drive selected");
    return std::make_unique<FixtureReader>(state);
  }
  void eject(const QString &id) override {if(id!="fixture") throw Error("Wrong drive selected");}
};
QString rootPath(QTemporaryDir &directory) {return QFileInfo(directory.path()).canonicalFilePath();}
QJsonArray chosen() {
  return {QJsonObject{{"number",1},{"title","Lumière 星"},{"artist","Fictional Quartet"}},
          QJsonObject{{"number",2},{"title","Lantern / Waltz"},{"artist","Second Fictional Artist"}}};
}
QJsonObject request(RipFiles &files,const QString &format="mp3",int quality=1) {
  return {{"operation","rip"},{"drive","fixture"},{"disc",fixtureDisc().json()},
    {"format",format},{"quality",quality},{"entries",files.entries()},{"destination",files.destination()},
    {"metadata",QJsonObject{{"album","Evening Lanterns 星"},{"albumArtist","Fictional Ensemble"},{"year","2026"},{"genre","Instrumental"}}}};
}
QByteArray macToc(const CdDisc &disc) {
  QByteArray result(4+(disc.tracks.size()+1)*11,0);
  qToBigEndian<quint16>(quint16(result.size()-2),reinterpret_cast<uchar *>(result.data())); result[2]=result[3]=1;
  for(int i=0;i<=disc.tracks.size();++i) {
    int pos=4+i*11; auto t=i<disc.tracks.size() ? disc.tracks[i] : CdTrack{0xa2,disc.tracks.back().first+disc.tracks.back().sectors,0,0};
    result[pos]=1; result[pos+1]=char(0x10|t.control); result[pos+3]=char(t.number);
    int time=t.first+150; result[pos+8]=char(time/(60*75));result[pos+9]=char(time/75%60);result[pos+10]=char(time%75);
  }
  return result;
}
QPushButton *button(QObject *o,const char *name) {return o->findChild<QPushButton *>(name);}
void writeFile(const QString &path,const QByteArray &bytes) {QFile f(path);if(!f.open(QIODevice::WriteOnly|QIODevice::NewOnly))throw Error("Fixture write failed");f.write(bytes);}
QString evidence() {
  auto path=qEnvironmentVariable("GENE_EVIDENCE_DIR",GENE_EVIDENCE_DIR); QDir().mkpath(path);return path;
}
}
class CdRipTests : public QObject {
  Q_OBJECT
private slots:
  void tocValidation() {
    auto disc=fixtureDisc(); QCOMPARE(parseMacCdToc(macToc(disc)).json(),disc.json());
    QVERIFY(disc.tracks[0].supported()); QVERIFY(!disc.tracks[2].supported());
    for(int control:{1,4,8}) {auto t=disc.tracks[0]; t.control=control; QVERIFY(!t.supported());}
    auto bytes=macToc(disc);
    for(int n:{0,3,7,int(bytes.size()-1)}) QVERIFY_EXCEPTION_THROWN(parseMacCdToc(bytes.left(n)),Error);
    auto multi=bytes;multi[3]=2;QVERIFY_EXCEPTION_THROWN(parseMacCdToc(multi),Error);
    auto duplicate=disc;duplicate.tracks[1].number=1;QVERIFY_EXCEPTION_THROWN(parseMacCdToc(macToc(duplicate)),Error);
    auto address=bytes;address[4+9]=60;QVERIFY_EXCEPTION_THROWN(parseMacCdToc(address),Error);
    auto overflow=disc;overflow.tracks[0].sectors=INT_MAX;QVERIFY_EXCEPTION_THROWN(overflow.validate(),Error);
    auto overlap=disc;overlap.tracks[1].first=20;QVERIFY_EXCEPTION_THROWN(overlap.validate(),Error);
    auto absent=bytes;absent[4+3*11+3]=char(0xa1);QVERIFY_EXCEPTION_THROWN(parseMacCdToc(absent),Error);
  }
  void encodeRoundTrip_data() {
    QTest::addColumn<QString>("format");QTest::addColumn<int>("quality");
    for(const QString &format:{"mp3","ogg"}) for(int quality:{0,1,3})
      QTest::newRow(qPrintable(format+QString::number(quality)))<<format<<quality;
  }
  void encodeRoundTrip() {
    QFETCH(QString,format);QFETCH(int,quality);QTemporaryDir temporary;auto folder=rootPath(temporary);
    auto sentinel=folder+"/existing.flac";writeFile(sentinel,"unchanged source");
    QVector<QJsonObject> events; FixtureBackend backend;
    {
      RipFiles files(folder,chosen(),format);
      runCdRequest(backend,request(files,format,quality),[&](auto event){events<<event;});
      QCOMPARE(events.back()["event"].toString(),QString("done"));
    }
    int completed=0,lastPercent=0;
    for(const auto &e:events) {
      if(e["event"]=="completed") ++completed;
      if(e["event"]=="progress") {QVERIFY(e["percent"].toInt()>=lastPercent); lastPercent=e["percent"].toInt();}
    }
    QCOMPARE(completed,2);QCOMPARE(lastPercent,100);
    for(const auto &value:chosen()) {
      auto entry=value.toObject();auto path=folder+"/"+ripFileName(entry["number"].toInt(),entry["title"].toString(),format);
      Decoder decoder(path,{},CdRate);auto metadata=decoder.metadata();
      QCOMPARE(metadata.title,entry["title"].toString());QCOMPARE(metadata.artist,entry["artist"].toString());
      QCOMPARE(metadata.album,QString("Evening Lanterns 星"));QCOMPARE(metadata.albumArtist,QString("Fictional Ensemble"));
      QCOMPARE(metadata.track,entry["number"].toInt());QCOMPARE(metadata.year,2026);QCOMPARE(metadata.rate,CdRate);QCOMPARE(metadata.channels,2);
      QCOMPARE(metadata.codec,format=="mp3" ? QString("mp3") : QString("vorbis"));
      QVector<float> pcm(8192);qint64 frames=0;double left=0,right=0,energy=0;
      while(auto count=decoder.read(pcm.data(),4096)) {
        for(size_t i=0;i<count;++i) {
          QVERIFY(std::isfinite(pcm[int(i*2)]));
          double t=double(frames+qint64(i))/CdRate;
          left+=pcm[int(i*2)]*std::sin(2*M_PI*440*t);right+=pcm[int(i*2+1)]*std::sin(2*M_PI*660*t);
          energy+=pcm[int(i*2)]*pcm[int(i*2)];
        }
        frames+=count;
      }
      QVERIFY2(qAbs(frames-qint64(3*CdRate))<=8,qPrintable(QString("Decoded frame count: %1").arg(frames)));
      QVERIFY(left/frames>.07);QVERIFY(right/frames>.055);QVERIFY(energy/frames>.01);
      decoder.seek(1.5);QVERIFY(decoder.read(pcm.data(),4096)>0);
    }
    QFile original(sentinel);QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),QByteArray("unchanged source"));
    QVERIFY(QDir(folder).entryList({".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
  }
  void outputSafety() {
    QTemporaryDir temporary;auto folder=rootPath(temporary);auto entry=chosen()[0].toObject();
    auto name=ripFileName(1,entry["title"].toString(),"mp3");writeFile(folder+"/"+name,"keep");
    QVERIFY_EXCEPTION_THROWN(RipFiles(folder,chosen(),"mp3"),Error);
    QFile kept(folder+"/"+name);QVERIFY(kept.open(QIODevice::ReadOnly));QCOMPARE(kept.readAll(),QByteArray("keep"));kept.close();
    QVERIFY(QFile::remove(folder+"/"+name));QVERIFY(QFile::link(folder+"/not-present",folder+"/"+name));
    QVERIFY_EXCEPTION_THROWN(RipFiles(folder,chosen(),"mp3"),Error);QVERIFY(QFileInfo(folder+"/"+name).isSymLink());QFile::remove(folder+"/"+name);
    QVERIFY_EXCEPTION_THROWN(RipFiles(folder,chosen(),"exe"),Error);
    auto longName=ripFileName(1,QString(500,QChar(0x661f))+"/../bad", "ogg");
    QVERIFY(!longName.contains('/'));QVERIFY(longName.toUtf8().size()<200);
    {
      RipFiles files(folder,chosen(),"mp3");auto job=request(files);
      auto part=folder+"/"+files.entries()[0].toObject()["temporary"].toString();
      QVERIFY(QFile::rename(part,folder+"/retained-part"));writeFile(part,"replacement");
      FixtureBackend backend;QVERIFY_EXCEPTION_THROWN(runCdRequest(backend,job,[](auto){}),Error);
    }
    // Cleanup never removes a substituted inode.
    auto replacements=QDir(folder).entryList({".gene-rip-*"},QDir::Files|QDir::Hidden);QCOMPARE(replacements.size(),1);
    QVERIFY(QFile::remove(folder+"/"+replacements[0]));
    {
      RipFiles files(folder,chosen(),"mp3");auto job=request(files);writeFile(folder+"/"+name,"late collision");
      FixtureBackend backend;QVERIFY_EXCEPTION_THROWN(runCdRequest(backend,job,[](auto){}),Error);
    }
    QVERIFY(QDir(folder).entryList({".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
  }
  void errorsAndRetries() {
    QTemporaryDir temporary;auto folder=rootPath(temporary);
    {
      FixtureBackend backend;backend.state->transient=2;RipFiles files(folder,chosen(),"ogg");
      runCdRequest(backend,request(files,"ogg"),[](auto){});QVERIFY(backend.state->readCalls>2);
    }
    for(auto name:QDir(folder).entryList({"*.ogg"},QDir::Files))QFile::remove(folder+"/"+name);
    for(int scenario=0;scenario<4;++scenario) {
      FixtureBackend backend;backend.state->failAt=scenario==0 ? 225 : -1;
      backend.state->shortAt=scenario==1 ? 0 : -1;backend.state->changed=scenario==2;
      int completed=0;
      {
        RipFiles files(folder,chosen(),"mp3");auto job=request(files);
        if(scenario==3) {auto d=fixtureDisc();--d.tracks[1].sectors;job["disc"]=d.json();}
        QVERIFY_EXCEPTION_THROWN(runCdRequest(backend,job,[&](auto e){if(e["event"]=="completed")++completed;}),Error);
      }
      QCOMPARE(completed,scenario==0 ? 1 : 0);
      QCOMPARE(QDir(folder).entryList({"*.mp3"},QDir::Files).size(),scenario==0 ? 1 : 0);
      QVERIFY(QDir(folder).entryList({".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
      for(auto name:QDir(folder).entryList({"*.mp3"},QDir::Files))QFile::remove(folder+"/"+name);
    }
    FixtureBackend backend;auto data=chosen();auto entry=data[0].toObject();entry["number"]=3;data[0]=entry;
    RipFiles files(folder,data,"mp3");QVERIFY_EXCEPTION_THROWN(runCdRequest(backend,request(files),[](auto){}),Error);
  }
  void noDriveAndMenu() {
    auto *dialog=new CdRipDialog(nullptr,QCoreApplication::applicationFilePath(),{"--fixture-worker","none"});QPointer<CdRipDialog> guard=dialog;
    dialog->show();QTRY_VERIFY(!dialog->isBusy()&&dialog->findChild<QLabel *>("cdStatus")->text().contains("No optical drive"));
    QVERIFY(!button(dialog,"cdRip")->isEnabled());QVERIFY(!button(dialog,"cdRead")->isEnabled());
    QVERIFY(!dialog->isModal());dialog->grab().save(evidence()+"/cd-no-drive.png");dialog->close();QTRY_VERIFY(!guard);
    QTemporaryDir temporary;Library db(rootPath(temporary)+"/profile");MainWindow window(db,true);window.show();
    auto actions=window.findChildren<QAction *>();auto it=std::find_if(actions.begin(),actions.end(),[](QAction *a){return a->text()=="Rip Audio CD…";});
    QVERIFY(it!=actions.end());(*it)->trigger();
    auto *native=window.findChild<CdRipDialog *>();QVERIFY(native);QVERIFY(!native->isModal());
    QTRY_VERIFY_WITH_TIMEOUT(!native->isBusy(),15000);native->close();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
  }
  void dialogRipCancelAndPlayback() {
    QTemporaryDir temporary;auto folder=rootPath(temporary);FixtureBackend source;
    {RipFiles input(folder,QJsonArray{chosen()[0]},"ogg");runCdRequest(source,request(input,"ogg"),[](auto){});}
    auto playable=folder+"/"+ripFileName(1,chosen()[0].toObject()["title"].toString(),"ogg");
    QDir().mkpath(folder+"/output");Library db(folder+"/profile");MainWindow window(db,true);window.show();window.openOnce(playable);
    QTRY_VERIFY(window.engine().playing());
    auto *dialog=new CdRipDialog(&window,QCoreApplication::applicationFilePath(),{"--fixture-worker","slow"});QPointer<CdRipDialog> guard=dialog;
    dialog->show();QTRY_VERIFY(!dialog->isBusy()&&button(dialog,"cdRead")->isEnabled());button(dialog,"cdRead")->click();
    auto *table=dialog->findChild<QTableWidget *>("cdTracks");QTRY_COMPARE(table->rowCount(),3);QTRY_VERIFY(!dialog->isBusy());
    QVERIFY(!(table->item(2,0)->flags()&Qt::ItemIsUserCheckable));
    dialog->findChild<QLineEdit *>("cdAlbum")->setText("Fictional Garden");dialog->findChild<QLineEdit *>("cdArtist")->setText("The Lantern Players");
    table->item(0,1)->setText("First Light");table->item(1,1)->setText("Moon / Waltz");
    bool choseFolder=false;
    QTimer::singleShot(50,dialog,[&]{
      auto *picker=dialog->findChild<QFileDialog *>();
      if(picker) {picker->setDirectory(folder+"/output");choseFolder=true;QMetaObject::invokeMethod(picker,"accept",Qt::QueuedConnection);}
    });
    button(dialog,"cdBrowse")->click();QVERIFY(choseFolder);
    QCOMPARE(dialog->findChild<QLineEdit *>("cdFolder")->text(),folder+"/output");
    auto *format=dialog->findChild<QComboBox *>("cdFormat");format->setCurrentIndex(1);QVERIFY(table->item(0,4)->text().endsWith(".ogg"));format->setCurrentIndex(0);
    button(dialog,"cdSelectAll")->click();
    dialog->grab().save(evidence()+"/cd-ready.png");dialog->resize(720,550);dialog->grab().save(evidence()+"/cd-narrow.png");
    button(dialog,"cdRip")->click();QVERIFY(dialog->isBusy());QVERIFY(!table->isEnabled());
    double energy=0;qint64 frames=0;QTimer timer;
    connect(&timer,&QTimer::timeout,&window,[&]{std::array<float,960> pcm{};window.engine().render(pcm.data(),480);frames+=480;for(float f:pcm)energy+=f*f;});timer.start(10);
    window.searchField()->setText("Lantern");QTRY_COMPARE(table->item(0,5)->text(),QString("Saved"));
    QVERIFY(frames>4800);QVERIFY(energy>0);dialog->grab().save(evidence()+"/cd-ripping.png");
    button(dialog,"cdCancel")->click();QTRY_VERIFY(!dialog->isBusy());timer.stop();
    QCOMPARE(QDir(folder+"/output").entryList({"*.mp3"},QDir::Files).size(),1);
    QVERIFY(QDir(folder+"/output").entryList({".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
    QVERIFY(dialog->findChild<QLabel *>("cdStatus")->text().contains("completed file"));
    button(dialog,"cdRip")->click();QTRY_VERIFY_WITH_TIMEOUT(!dialog->isBusy(),10000);
    QCOMPARE(QDir(folder+"/output").entryList({"*.mp3"},QDir::Files).size(),2);
    Decoder saved(folder+"/output/01 - First Light.mp3");QCOMPARE(saved.metadata().album,QString("Fictional Garden"));QCOMPARE(saved.metadata().artist,QString("The Lantern Players"));
    button(dialog,"cdEject")->click();QTRY_VERIFY(!dialog->isBusy());QCOMPARE(table->rowCount(),0);
    dialog->close();QTRY_VERIFY(!guard);
  }
  void workerCrashAndClose_data() {QTest::addColumn<QString>("mode");for(const auto &m:{"crash","hang"})QTest::newRow(m)<<QString(m);}
  void workerCrashAndClose() {
    QFETCH(QString,mode);QTemporaryDir temporary;auto folder=rootPath(temporary);
    auto *dialog=new CdRipDialog(nullptr,QCoreApplication::applicationFilePath(),{"--fixture-worker",mode});QPointer<CdRipDialog> guard=dialog;dialog->show();
    QTRY_VERIFY(!dialog->isBusy()&&button(dialog,"cdRead")->isEnabled());button(dialog,"cdRead")->click();
    QTRY_VERIFY(!dialog->isBusy());dialog->findChild<QLineEdit *>("cdFolder")->setText(folder);button(dialog,"cdSelectAll")->click();button(dialog,"cdRip")->click();QVERIFY(dialog->isBusy());
    if(mode=="hang") {QTRY_COMPARE(dialog->findChild<QTableWidget *>("cdTracks")->item(0,5)->text(),QString("Ripping…"));dialog->close();QTRY_VERIFY_WITH_TIMEOUT(!guard,5000);}
    else {QTRY_VERIFY(!dialog->isBusy());QVERIFY(dialog->findChild<QLabel *>("cdStatus")->text().contains("unexpectedly"));dialog->close();QTRY_VERIFY(!guard);}
    QVERIFY(QDir(folder).entryList({"*.mp3",".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
  }
  void timeoutAndApplicationClose() {
    QTemporaryDir temporary;auto folder=rootPath(temporary);Library db(folder+"/profile");MainWindow window(db,true);window.show();
    window.showCdRipper(QCoreApplication::applicationFilePath(),{"--fixture-worker","hang"});
    auto *dialog=window.findChild<CdRipDialog *>();QPointer<CdRipDialog> guard=dialog;
    QTRY_VERIFY(!dialog->isBusy()&&button(dialog,"cdRead")->isEnabled());button(dialog,"cdRead")->click();QTRY_VERIFY(!dialog->isBusy());
    dialog->findChild<QLineEdit *>("cdFolder")->setText(folder);button(dialog,"cdRip")->click();QVERIFY(dialog->isBusy());
    QTRY_COMPARE(dialog->findChild<QTableWidget *>("cdTracks")->item(0,5)->text(),QString("Ripping…"));
    auto *deadline=dialog->findChild<QTimer *>("cdDeadline");QVERIFY(deadline);deadline->start(25);
    QTRY_VERIFY(!dialog->isBusy());QVERIFY(dialog->findChild<QLabel *>("cdStatus")->text().contains("did not respond"));
    button(dialog,"cdRip")->click();QVERIFY(dialog->isBusy());window.close();
    QTRY_VERIFY_WITH_TIMEOUT(!guard,5000);QTRY_VERIFY(!window.isVisible());
    QVERIFY(QDir(folder).entryList({"*.mp3",".gene-rip-*"},QDir::Files|QDir::Hidden).isEmpty());
  }
  void missingWorker() {
    auto *dialog=new CdRipDialog(nullptr,"/unavailable/gene-cd-worker");QPointer<CdRipDialog> guard=dialog;dialog->show();
    QTRY_VERIFY(dialog->findChild<QLabel *>("cdStatus")->text().contains("could not start"));QVERIFY(!dialog->isBusy());dialog->close();QTRY_VERIFY(!guard);
  }
};
int main(int argc,char **argv) {
  if(argc>1 && QByteArray(argv[1])=="--fixture-worker") {
    QCoreApplication app(argc,argv);FixtureBackend backend;if(argc>2)backend.state->mode=QString::fromLocal8Bit(argv[2]);return cdWorkerMain(backend);
  }
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc,argv);CdRipTests tests;return QTest::qExec(&tests,argc,argv);
}
#include "test_cdrip.moc"
