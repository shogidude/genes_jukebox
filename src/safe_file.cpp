// SPDX-License-Identifier: Apache-2.0
#include "safe_file.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace gene {
void createPrivateDirectory(const QString &path) {
  if (!QDir::isAbsolutePath(path) || path.contains(QChar('\0')))
    throw Error("Choose an absolute profile path.");
  int parent = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  for (const auto &part :
       QDir::cleanPath(path).split('/', Qt::SkipEmptyParts)) {
    auto name = QFile::encodeName(part);
    int next = ::openat(parent, name.constData(),
                        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (next < 0 && errno == ENOENT) {
      if (::mkdirat(parent, name.constData(), 0700) && errno != EEXIST) {
        ::close(parent);
        throw Error("Cannot create the private profile folder.");
      }
      next = ::openat(parent, name.constData(),
                      O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    }
    ::close(parent);
    parent = next;
    if (parent < 0)
      throw Error("Profile folders must not contain substituted links.");
  }
  ::close(parent);
}
SafeFile::SafeFile(const QString &path, const std::optional<Identity> &expected,
                   bool directory) {
  auto clean = QDir::cleanPath(path);
  if (!QDir::isAbsolutePath(clean) || clean.contains(QChar('\0')))
    throw Error("Choose an absolute local path.");
  int parent = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  const auto parts = clean.split('/', Qt::SkipEmptyParts);
  for (int i = 0; i < parts.size(); ++i) {
    auto bytes = QFile::encodeName(parts[i]);
    int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;
    if (i + 1 < parts.size() || directory)
      flags |= O_DIRECTORY;
    int next = ::openat(parent, bytes.constData(), flags);
    ::close(parent);
    parent = next;
    if (parent < 0)
      throw Error(QString("Cannot open %1 safely: %2")
                      .arg(path, QString::fromLocal8Bit(strerror(errno))));
  }
  descriptor = parent;
  struct stat st{};
  if (fstat(descriptor, &st) ||
      !(directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode))) {
    ::close(descriptor);
    descriptor = -1;
    throw Error(
        "Only ordinary local files and selected directories are allowed.");
  }
  if (expected && identity() != *expected) {
    ::close(descriptor);
    descriptor = -1;
    throw Error("The selected file changed. Review it again before opening.");
  }
}
SafeFile::~SafeFile() {
  if (descriptor >= 0)
    ::close(descriptor);
}
Identity SafeFile::identity() const {
  struct stat s{};
  if (fstat(descriptor, &s))
    throw Error("Cannot inspect open file.");
#ifdef __APPLE__
  auto ns = s.st_mtimespec;
#else
  auto ns = s.st_mtim;
#endif
  return {quint64(s.st_dev), quint64(s.st_ino), quint64(s.st_size),
          qint64(ns.tv_sec) * 1000000000 + ns.tv_nsec};
}
Identity SafeFile::inspect(const QString &p, bool d) {
  return SafeFile(p, {}, d).identity();
}
qint64 SafeFile::read(char *p, qint64 n) {
  return ::read(descriptor, p, size_t(n));
}
qint64 SafeFile::seek(qint64 p, int mode) {
  return ::lseek(descriptor, p, mode);
}
bool SafeFile::equalFiles(const QString &a, const Identity &ai,
                          const QString &b, const Identity &bi,
                          std::atomic_bool *cancel) {
  SafeFile x(a, ai), y(b, bi);
  if (ai.size != bi.size)
    return false;
  QByteArray u(65536, 0), v(65536, 0);
  while (true) {
    if (cancel && *cancel)
      throw Error("Comparison canceled.");
    auto n = x.read(u.data(), u.size()), m = y.read(v.data(), v.size());
    if (n < 0 || m < 0)
      throw Error("Read error while comparing.");
    if (n != m)
      return false;
    if (!n)
      break;
    if (memcmp(u.data(), v.data(), size_t(n)))
      return false;
  }
  if (x.identity() != ai || y.identity() != bi)
    throw Error("File changed during comparison.");
  return true;
}
void writeNewFile(const QString &p, const QByteArray &data, bool overwrite) {
  QString ext = QFileInfo(p).suffix().toLower();
  if (ext != "m3u8" && ext != "gene-backup" && ext != "json")
    throw Error(
        "Choose a new playlist, backup, or settings file; never a music file.");
  SafeFile parent(QFileInfo(p).absolutePath(), {}, true);
  auto name = QFile::encodeName(QFileInfo(p).fileName());
  int fd = ::openat(parent.fd(), name.constData(),
                    O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (fd < 0 && errno == EEXIST && overwrite && ext == "m3u8") {
    struct stat s{};
    if (fstatat(parent.fd(), name.constData(), &s, AT_SYMLINK_NOFOLLOW) ||
        !S_ISREG(s.st_mode) || s.st_nlink != 1)
      throw Error("Unsafe playlist destination.");
    SafeFile existing(p);
    auto verifiedIdentity = existing.identity();
    if (existing.identity().size > 4 * 1024 * 1024)
      throw Error("Existing playlist exceeds the safety limit.");
    QByteArray content(int(existing.identity().size), 0);
    if (existing.read(content.data(), content.size()) != content.size())
      throw Error("Cannot verify existing playlist.");
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString decoded = utf8.decode(content);
    if (utf8.hasError())
      throw Error("Existing destination is not a UTF-8 playlist.");
    for (auto c : decoded)
      if (c.unicode() < 32 && c != '\n' && c != '\r' && c != '\t')
        throw Error(
            "A binary or music file cannot be overwritten as a playlist.");
    if (existing.identity() != verifiedIdentity)
      throw Error("Playlist changed during verification.");
    fd = ::openat(parent.fd(), name.constData(),
                  O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    struct stat opened{};
    if (fd >= 0 && (fstat(fd, &opened) || opened.st_ino != s.st_ino ||
                    opened.st_dev != s.st_dev || opened.st_size != s.st_size)) {
      ::close(fd);
      fd = -1;
    }
    if (fd >= 0 && ftruncate(fd, 0)) {
      ::close(fd);
      throw Error("Cannot truncate the confirmed playlist destination.");
    }
  }
  if (fd < 0)
    throw Error("Destination must be a new file, or a confirmed existing M3U8 "
                "playlist.");
  qint64 done = 0;
  while (done < data.size()) {
    auto n = ::write(fd, data.constData() + done, size_t(data.size() - done));
    if (n <= 0) {
      ::close(fd);
      throw Error("Could not write destination.");
    }
    done += n;
  }
  fsync(fd);
  ::close(fd);
}
} // namespace gene
