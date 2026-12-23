// SPDX-License-Identifier: Apache-2.0
#include "cdrip.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef Q_OS_MACOS
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOBSD.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/storage/IOCDBlockStorageDevice.h>
#include <IOKit/storage/IOCDMedia.h>
#include <IOKit/storage/IOCDMediaBSDClient.h>
#include <IOKit/storage/IOCDTypes.h>
#include <IOKit/storage/IOMedia.h>
#else
#include <linux/cdrom.h>
#endif

namespace gene {
namespace {
QString ioError(const QString &operation) {
  return operation + ": " + QString::fromLocal8Bit(strerror(errno)) +
         ". Check the audio CD, drive connection and access permissions.";
}
class NativeReader : public CdReader {
public:
  explicit NativeReader(const QString &path) {
    fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) throw Error(ioError("Cannot open the selected CD drive"));
    struct stat info{};
    if (fstat(fd, &info) || !(S_ISCHR(info.st_mode) || S_ISBLK(info.st_mode))) {
      ::close(fd); fd = -1;
      throw Error("The selected device is no longer an optical drive.");
    }
  }
  ~NativeReader() override { if (fd >= 0) ::close(fd); }
  CdDisc disc() override {
#ifdef Q_OS_MACOS
    QByteArray bytes(16384, 0);
    dk_cd_read_toc_t request{};
    request.format = kCDTOCFormatTOC;
    request.bufferLength = uint16_t(bytes.size());
    request.buffer = bytes.data();
    if (ioctl(fd, DKIOCCDREADTOC, &request)) throw Error(ioError("Cannot read the audio CD's track list"));
    if (request.bufferLength > bytes.size()) throw Error("Invalid CD table of contents.");
    bytes.resize(request.bufferLength);
    return parseMacCdToc(bytes);
#else
    cdrom_tochdr header{};
    if (ioctl(fd, CDROMREADTOCHDR, &header)) throw Error(ioError("Cannot read the audio CD's track list"));
    if (header.cdth_trk0 < 1 || header.cdth_trk1 > 99 || header.cdth_trk1 < header.cdth_trk0)
      throw Error("Invalid CD track range.");
    cdrom_multisession session{}; session.addr_format = CDROM_LBA;
    if (ioctl(fd, CDROMMULTISESSION, &session) == 0 && session.addr.lba > 0)
      throw Error("Multi-session CDs are not supported by this ripper.");
    QVector<CdTrack> starts;
    int leadout = 0;
    for (int n = header.cdth_trk0; n <= header.cdth_trk1 + 1; ++n) {
      cdrom_tocentry entry{};
      entry.cdte_track = n > header.cdth_trk1 ? CDROM_LEADOUT : n;
      entry.cdte_format = CDROM_LBA;
      if (ioctl(fd, CDROMREADTOCENTRY, &entry)) throw Error(ioError("Cannot read a CD track boundary"));
      if (n > header.cdth_trk1) leadout = entry.cdte_addr.lba;
      else starts.push_back({n, entry.cdte_addr.lba, 0, entry.cdte_ctrl});
    }
    return cdDiscFromStarts(starts, leadout);
#endif
  }
  QByteArray read(int first, int count) override {
    if (first < 0 || count < 1 || count > 16) throw Error("Invalid CD read range.");
    QByteArray data(count * CdSectorBytes, 0);
#ifdef Q_OS_MACOS
    dk_cd_read_t request{};
    request.offset = quint64(first) * CdSectorBytes;
    request.sectorArea = kCDSectorAreaUser;
    request.sectorType = kCDSectorTypeCDDA;
    request.bufferLength = uint32_t(data.size()); request.buffer = data.data();
    if (ioctl(fd, DKIOCCDREAD, &request)) throw Error(ioError("Audio CD read failed"));
    if (request.bufferLength != data.size()) throw Error("The drive returned incomplete audio data.");
#else
    cdrom_read_audio request{};
    request.addr.lba = first; request.addr_format = CDROM_LBA;
    request.nframes = count; request.buf = reinterpret_cast<unsigned char *>(data.data());
    if (ioctl(fd, CDROMREADAUDIO, &request)) throw Error(ioError("Audio CD read failed"));
#endif
    return data;
  }
private:
  int fd = -1;
};

#ifdef Q_OS_MACOS
struct IoObject {
  io_object_t value = 0;
  ~IoObject() { if (value) IOObjectRelease(value); }
};
QString cfString(CFTypeRef value) {
  if (!value || CFGetTypeID(value) != CFStringGetTypeID()) return {};
  return QString::fromCFString(static_cast<CFStringRef>(value));
}
QString property(io_registry_entry_t entry, CFStringRef key) {
  auto value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
  auto result = cfString(value);
  if (value) CFRelease(value);
  return result;
}
QString cdBsdName(io_registry_entry_t drive) {
  IoObject children;
  if (IORegistryEntryCreateIterator(drive, kIOServicePlane, kIORegistryIterateRecursively, &children.value))
    throw Error("Cannot inspect the selected optical drive.");
  while (auto child = IOIteratorNext(children.value)) {
    IoObject entry{child};
    if (!IOObjectConformsTo(child, kIOCDMediaClass)) continue;
    auto whole = IORegistryEntryCreateCFProperty(child, CFSTR(kIOMediaWholeKey), kCFAllocatorDefault, 0);
    bool isWhole = whole && CFEqual(whole, kCFBooleanTrue);
    if (whole) CFRelease(whole);
    if (isWhole) {
      auto bsd = property(child, CFSTR(kIOBSDNameKey));
      if (QRegularExpression("^disk[0-9]+$").match(bsd).hasMatch()) return bsd;
    }
  }
  throw Error("No audio CD is available in this drive. Insert a CD and refresh.");
}
struct DaResult { bool done = false; DAReturn status = 0; };
void daCallback(DADiskRef, DADissenterRef dissenter, void *context) {
  auto &result = *static_cast<DaResult *>(context);
  result.status = dissenter ? DADissenterGetStatus(dissenter) : 0;
  result.done = true;
}
void awaitDisk(DaResult &result) {
  QElapsedTimer timer; timer.start();
  while (!result.done && timer.elapsed() < 20000)
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, .1, true);
  if (!result.done) throw Error("The drive did not respond to the eject request.");
  if (result.status) throw Error("The CD could not be ejected. Close other applications using the disc and try again.");
}
#endif

class NativeBackend : public CdBackend {
public:
  QVector<CdDrive> drives() override {
    QVector<CdDrive> result;
#ifdef Q_OS_MACOS
    IoObject iterator;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(kIOCDBlockStorageDeviceClass), &iterator.value))
      throw Error("Cannot enumerate optical drives.");
    while (auto device = IOIteratorNext(iterator.value)) {
      IoObject entry{device}; uint64_t id = 0;
      if (IORegistryEntryGetRegistryEntryID(device, &id)) continue;
      io_name_t name{}; IORegistryEntryGetName(device, name);
      auto label = QString::fromUtf8(name);
      if (label.isEmpty()) label = "Optical drive";
      result.push_back({QString::number(id), label + QString(" (%1)").arg(result.size()+1)});
    }
#else
    QDir blocks("/sys/class/block");
    for (const auto &name : blocks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      if (!QRegularExpression("^sr[0-9]+$").match(name).hasMatch()) continue;
      QFile type(blocks.filePath(name + "/device/type"));
      if (!type.open(QIODevice::ReadOnly) || type.readAll().trimmed() != "5") continue;
      QFile model(blocks.filePath(name + "/device/model"));
      QString label = "Optical drive";
      if (model.open(QIODevice::ReadOnly)) label = QString::fromLocal8Bit(model.readAll()).trimmed();
      result.push_back({"/dev/" + name, label + " (" + name + ")"});
    }
#endif
    return result;
  }
  QString path(const QString &id) {
    auto available = drives();
    if (std::none_of(available.begin(), available.end(), [&](const CdDrive &d) { return d.id == id; }))
      throw Error("The selected optical drive is no longer connected. Refresh the drive list.");
#ifdef Q_OS_MACOS
    IoObject entry{IOServiceGetMatchingService(kIOMainPortDefault, IORegistryEntryIDMatching(id.toULongLong()))};
    if (!entry.value || !IOObjectConformsTo(entry.value, kIOCDBlockStorageDeviceClass))
      throw Error("The selected device is no longer an optical drive.");
    return "/dev/r" + cdBsdName(entry.value);
#else
    return id;
#endif
  }
  std::unique_ptr<CdReader> open(const QString &id) override { return std::make_unique<NativeReader>(path(id)); }
  void eject(const QString &id) override {
    auto device = path(id);
#ifdef Q_OS_MACOS
    auto session = DASessionCreate(kCFAllocatorDefault);
    if (!session) throw Error("Cannot communicate with macOS Disk Arbitration.");
    auto bsd = device.mid(6).toUtf8(); // /dev/rdiskN -> diskN
    auto disk = DADiskCreateFromBSDName(kCFAllocatorDefault, session, bsd.constData());
    if (!disk) { CFRelease(session); throw Error("The selected disc is no longer available."); }
    DASessionScheduleWithRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    try {
      DaResult unmount; DADiskUnmount(disk, kDADiskUnmountOptionWhole, daCallback, &unmount); awaitDisk(unmount);
      DaResult eject; DADiskEject(disk, kDADiskEjectOptionDefault, daCallback, &eject); awaitDisk(eject);
    } catch (...) {
      DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
      CFRelease(disk); CFRelease(session); throw;
    }
    DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(disk); CFRelease(session);
#else
    int fd = ::open(QFile::encodeName(device).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) throw Error(ioError("Cannot open the CD drive for eject"));
    int error = ioctl(fd, CDROMEJECT); int saved = errno; ::close(fd); errno = saved;
    if (error) throw Error(ioError("Cannot eject the CD"));
#endif
  }
};
} // namespace
std::unique_ptr<CdBackend> nativeCdBackend() { return std::make_unique<NativeBackend>(); }
} // namespace gene
