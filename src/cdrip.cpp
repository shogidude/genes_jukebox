// SPDX-License-Identifier: Apache-2.0
#include "cdrip.h"
#include "cd_encode.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef Q_OS_LINUX
#include <linux/fs.h>
#include <sys/syscall.h>
#endif

namespace gene {
QJsonObject CdTrack::json() const {
  return {{"number",number},{"first",first},{"sectors",sectors},{"control",control}};
}
QJsonObject CdDisc::json() const {
  QJsonArray a; for (const auto &t : tracks) a.append(t.json());
  return {{"tracks",a}};
}
void CdDisc::validate() const {
  if (tracks.isEmpty() || tracks.size() > 99) throw Error("Invalid CD track count.");
  int end = -1, previous = 0;
  for (const auto &t : tracks) {
    if (t.number < 1 || t.number > 99 || t.number <= previous ||
        t.first < 0 || t.first < end || t.sectors < 1 || t.sectors > 450000 ||
        t.first > 450000-t.sectors || t.control < 0 || t.control > 15)
      throw Error("Invalid or overlapping CD track boundaries.");
    end = t.first+t.sectors; previous = t.number;
  }
}
CdDisc CdDisc::fromJson(const QJsonObject &j) {
  CdDisc d;
  auto a = j["tracks"].toArray();
  if (a.size() > 99) throw Error("Too many CD tracks.");
  for (const auto &v : a) {
    auto t = v.toObject();
    d.tracks.push_back({t["number"].toInt(-1),t["first"].toInt(-1),t["sectors"].toInt(-1),t["control"].toInt(-1)});
  }
  d.validate(); return d;
}
CdDisc cdDiscFromStarts(const QVector<CdTrack> &starts, int leadout) {
  CdDisc d{starts};
  for (int i = 0; i < d.tracks.size(); ++i) {
    qint64 end = i+1 < d.tracks.size() ? d.tracks[i+1].first : leadout;
    qint64 length = end - d.tracks[i].first;
    if (length < 1 || length > 450000) throw Error("Invalid CD track length.");
    d.tracks[i].sectors = int(length);
  }
  d.validate(); return d;
}
CdDisc parseMacCdToc(const QByteArray &bytes) {
  if (bytes.size() < 4) throw Error("Incomplete CD table of contents.");
  auto *p = reinterpret_cast<const uchar *>(bytes.constData());
  int length = qFromBigEndian<quint16>(p)+2;
  if (length < 4 || length > bytes.size() || (length-4)%11 || !p[2] || p[2] != p[3])
    throw Error("Invalid or multi-session CD table of contents.");
  QVector<CdTrack> starts; int leadout = -1;
  auto lba = [](const uchar *m) {
    if (m[0] > 99 || m[1] > 59 || m[2] > 74) throw Error("Invalid CD time address.");
    int value = (int(m[0])*60+int(m[1]))*75+int(m[2])-150;
    if (value < 0) throw Error("Invalid CD track start.");
    return value;
  };
  for (int at = 4; at < length; at += 11) {
    auto *t = p+at;
    if (t[0] != p[2] || (t[1] >> 4) != 1 || t[2] != 0) continue;
    if (t[3] >= 1 && t[3] <= 99) starts.push_back({int(t[3]),lba(t+8),0,int(t[1]&15)});
    if (t[3] == 0xa2) {
      if (leadout != -1) throw Error("Duplicate CD lead-out.");
      leadout = lba(t+8);
    }
  }
  std::sort(starts.begin(), starts.end(), [](const CdTrack &a,const CdTrack &b){return a.number < b.number;});
  return cdDiscFromStarts(starts,leadout);
}
QString ripFileName(int number, const QString &title, const QString &format) {
  if (number < 1 || number > 99 || (format != "mp3" && format != "ogg"))
    throw Error("Choose MP3 or Ogg Vorbis and a valid CD track.");
  auto name = title.normalized(QString::NormalizationForm_C).simplified();
  name.replace(QRegularExpression("[\\\\/:*?\"<>|\\x{0000}-\\x{001f}\\x{007f}]"), "_");
  while (name.toUtf8().size() > 160) name.chop(1);
  if (!name.isEmpty() && name.back().isHighSurrogate()) name.chop(1);
  while (name.endsWith('.') || name.endsWith(' ')) name.chop(1);
  if (name.isEmpty()) name = "Track " + QString::number(number);
  return QString("%1 - %2.%3").arg(number,2,10,QChar('0')).arg(name,format);
}
namespace {
bool sameFile(const struct stat &s, const QJsonObject &j) {
  return QString::number(quint64(s.st_dev)) == j["device"].toString() &&
         QString::number(quint64(s.st_ino)) == j["inode"].toString();
}
QJsonObject fileId(const struct stat &s) {
  return {{"device",QString::number(quint64(s.st_dev))},{"inode",QString::number(quint64(s.st_ino))}};
}
void cleanup(int directory, const QJsonArray &entries) {
  for (auto v : entries) {
    auto j = v.toObject(); auto name = j["temporary"].toString().toUtf8();
    struct stat st{};
    if (!fstatat(directory,name.constData(),&st,AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode) && sameFile(st,j))
      unlinkat(directory,name.constData(),0);
  }
}
void requireAbsent(int directory, const QString &name) {
  struct stat s{};
  if (!fstatat(directory,QFile::encodeName(name).constData(),&s,AT_SYMLINK_NOFOLLOW) || errno != ENOENT)
    throw Error("An output file already exists or cannot be inspected: " + name + ". Choose another folder or edit the track title.");
}
void publishNew(int directory, const char *temporary, const char *filename) {
#ifdef Q_OS_MACOS
  int result = renameatx_np(directory,temporary,directory,filename,RENAME_EXCL);
#else
  int result = int(syscall(SYS_renameat2,directory,temporary,directory,filename,RENAME_NOREPLACE));
  if (result && (errno==ENOSYS || errno==EINVAL || errno==EOPNOTSUPP)) {
    result = linkat(directory,temporary,directory,filename,0);
    if (!result) unlinkat(directory,temporary,0);
  }
#endif
  if (result) throw Error("Cannot save the finished track without replacing another file. Check the output folder and filesystem. No existing file was overwritten.");
}
QString text(const QJsonObject &j, const QString &key) {
  auto value = j[key].toString();
  if (value.size() > 512 || value.contains(QChar('\0'))) throw Error("Track metadata is too long or contains invalid text.");
  return value;
}
struct FileDescriptor {
  int fd = -1;
  ~FileDescriptor() { if (fd >= 0) ::close(fd); }
};
} // namespace
RipFiles::RipFiles(const QString &destination, const QJsonArray &tracks, const QString &format)
    : folder(destination), directory(std::make_unique<SafeFile>(destination,std::nullopt,true)) {
  if (tracks.isEmpty() || tracks.size() > 99) throw Error("Select at least one audio track.");
  try {
    QSet<QString> names;
    for (const auto &v : tracks) {
      auto t = v.toObject();
      auto name = ripFileName(t["number"].toInt(),text(t,"title"),format);
      if (names.contains(name.toCaseFolded())) throw Error("Two selected tracks have the same output filename.");
      names.insert(name.toCaseFolded()); requireAbsent(directory->fd(),name);
    }
    for (const auto &v : tracks) {
      auto t = v.toObject();
      auto name = ripFileName(t["number"].toInt(),text(t,"title"),format);
      auto temporary = ".gene-rip-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".part";
      FileDescriptor output{openat(directory->fd(),temporary.toUtf8().constData(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600)};
      if (output.fd < 0) throw Error("Cannot create a new output file in the selected folder. Check free space and permissions.");
      struct stat st{};
      if (fstat(output.fd,&st)) { unlinkat(directory->fd(),temporary.toUtf8().constData(),0); throw Error("Cannot inspect the new output file."); }
      auto entry = fileId(st);
      entry["number"] = t["number"]; entry["title"] = text(t,"title"); entry["artist"] = text(t,"artist");
      entry["filename"] = name; entry["temporary"] = temporary;
      prepared.append(entry);
    }
  } catch (...) { cleanup(directory->fd(),prepared); throw; }
}
RipFiles::~RipFiles() { cleanup(directory->fd(),prepared); }
QJsonArray RipFiles::completed() const {
  QJsonArray result;
  for (auto value:prepared) {
    auto entry=value.toObject();auto name=QFile::encodeName(entry["filename"].toString());struct stat info{};
    if (!fstatat(directory->fd(),name.constData(),&info,AT_SYMLINK_NOFOLLOW) && S_ISREG(info.st_mode) && sameFile(info,entry)) result.append(entry);
  }
  return result;
}
QJsonObject RipFiles::destination() const {
  auto id = directory->identity();
  return {{"path",folder},{"device",QString::number(id.device)},{"inode",QString::number(id.inode)}};
}
void runCdRequest(CdBackend &backend, const QJsonObject &request, const RipEvent &notify) {
  auto operation = request["operation"].toString();
  if (operation == "drives") {
    QJsonArray drives;
    for (const auto &d : backend.drives()) drives.append(QJsonObject{{"id",d.id},{"name",d.name}});
    notify({{"event","drives"},{"drives",drives}}); return;
  }
  auto id = request["drive"].toString();
  if (id.isEmpty() || id.size() > 1024) throw Error("Choose an optical drive.");
  if (operation == "eject") { backend.eject(id); notify({{"event","ejected"}}); return; }
  if (operation != "probe" && operation != "rip") throw Error("Unknown CD operation.");
  auto reader = backend.open(id); auto disc = reader->disc(); disc.validate();
  if (operation == "probe") { notify({{"event","disc"},{"disc",disc.json()}}); return; }
  auto expected = CdDisc::fromJson(request["disc"].toObject());
  if (disc.json() != expected.json()) throw Error("The CD changed. Refresh its track list before ripping.");
  auto format = request["format"].toString(); int quality = request["quality"].toInt(-1);
  if ((format != "mp3" && format != "ogg") || quality < 0 || quality > 3) throw Error("Invalid output format or quality.");
  auto metadata = request["metadata"].toObject();
  for (const auto &key : {"album","albumArtist","genre","year"}) text(metadata,key);
  auto entries = request["entries"].toArray();
  if (entries.isEmpty() || entries.size() > 99) throw Error("Select at least one audio track.");
  auto destination = request["destination"].toObject(); auto folder = destination["path"].toString();
  SafeFile directory(folder,std::nullopt,true); struct stat dir{};
  if (fstat(directory.fd(),&dir) || !sameFile(dir,destination)) throw Error("The output folder changed. Choose it again.");
  QVector<CdTrack> selected; QSet<int> numbers; QSet<QString> temporaryNames; qint64 total = 0;
  for (const auto &v : entries) {
    auto e = v.toObject(); int n = e["number"].toInt();
    auto it = std::find_if(disc.tracks.begin(),disc.tracks.end(),[&](const CdTrack &t){return t.number == n;});
    if (it == disc.tracks.end() || !it->supported() || numbers.contains(n)) throw Error("Select ordinary stereo audio tracks only.");
    numbers.insert(n); selected.append(*it); total += it->sectors;
    auto name = ripFileName(n,text(e,"title"),format);
    if (name != e["filename"].toString()) throw Error("Invalid output filename.");
    requireAbsent(directory.fd(),name); text(e,"artist");
    auto temporary = e["temporary"].toString();
    if (!QRegularExpression("^\\.gene-rip-[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\\.part$").match(temporary).hasMatch() || temporaryNames.contains(temporary))
      throw Error("Invalid temporary output file.");
    temporaryNames.insert(temporary);
    struct stat s{};
    if (fstatat(directory.fd(),temporary.toUtf8().constData(),&s,AT_SYMLINK_NOFOLLOW) || !S_ISREG(s.st_mode) || s.st_nlink != 1 || s.st_size != 0 || !sameFile(s,e))
      throw Error("An output file changed before ripping started.");
  }
  qint64 completedSectors = 0;
  for (int i = 0; i < entries.size(); ++i) {
    auto e = entries[i].toObject(); auto t = selected[i];
    if (reader->disc().json() != expected.json()) throw Error("The CD changed while ripping.");
    auto temporary = e["temporary"].toString().toUtf8();
    FileDescriptor output{openat(directory.fd(),temporary.constData(),O_WRONLY|O_NOFOLLOW|O_CLOEXEC)};
    struct stat s{};
    if (output.fd < 0 || fstat(output.fd,&s) || !sameFile(s,e) || !S_ISREG(s.st_mode) || s.st_nlink != 1 || s.st_size != 0)
      throw Error("An output file was replaced before encoding.");
    auto tags = metadata; tags["title"] = text(e,"title"); tags["artist"] = text(e,"artist");
    tags["number"] = t.number; tags["total"] = disc.tracks.size();
    notify({{"event","progress"},{"track",t.number},{"percent",int(completedSectors*100/total)}});
    encodeCdTrack(*reader,t,tags,format,quality,output.fd,[&](int sectors) {
      notify({{"event","progress"},{"track",t.number},{"percent",int((completedSectors+sectors)*100/total)}});
    });
    if (reader->disc().json() != expected.json()) throw Error("The CD changed before this track finished.");
    auto current = SafeFile::inspect(folder,true);
    if (QString::number(current.device) != destination["device"].toString() || QString::number(current.inode) != destination["inode"].toString())
      throw Error("The output folder moved or changed while ripping.");
    if (fsync(output.fd)) throw Error("Cannot save the finished track. Check the output drive's free space and connection.");
    struct stat currentPart{};
    if (fstatat(directory.fd(),temporary.constData(),&currentPart,AT_SYMLINK_NOFOLLOW) ||
        !S_ISREG(currentPart.st_mode) || currentPart.st_nlink != 1 || !sameFile(currentPart,e))
      throw Error("The temporary output was replaced while ripping.");
    auto filename = QFile::encodeName(e["filename"].toString());
    publishNew(directory.fd(),temporary.constData(),filename.constData()); fsync(directory.fd());
    completedSectors += t.sectors;
    notify({{"event","completed"},{"track",t.number},{"filename",e["filename"]}});
  }
  notify({{"event","done"},{"count",entries.size()}});
}
int cdWorkerMain(CdBackend &backend) {
  QFile input; input.open(stdin,QIODevice::ReadOnly);
  auto bytes = input.read(512*1024+1);
  auto event = [](const QJsonObject &j) {
    auto line = QJsonDocument(j).toJson(QJsonDocument::Compact)+'\n';
    fwrite(line.constData(),1,size_t(line.size()),stdout); fflush(stdout);
  };
  try {
    if (bytes.size() > 512*1024) throw Error("CD request is too large.");
    QJsonParseError error; auto document = QJsonDocument::fromJson(bytes,&error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) throw Error("Invalid CD request.");
    runCdRequest(backend,document.object(),event);
    return 0;
  } catch (const std::exception &error) {
    event({{"event","error"},{"message",QString::fromUtf8(error.what())}}); return 1;
  }
}
} // namespace gene
