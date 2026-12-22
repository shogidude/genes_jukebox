// SPDX-License-Identifier: Apache-2.0
#include "scanner.h"
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace gene {
QVector<ScanItem>
Scanner::scan(const QVector<ScanRoot> &roots,
              const QHash<QString, Track> &known, std::atomic_bool &cancel,
              std::function<void(int, const QString &)> progress) {
  QVector<ScanItem> items;
  int seen = 0;
  QSet<QString> visited;
  for (const auto &root : roots) {
    if (cancel)
      break;
    try {
      SafeFile rootFile(root.path, root.identity, true);
      std::function<void(const QString &, int)> walk = [&](const QString &path,
                                                           int depth) {
        if (cancel)
          return;
        if (depth > 64)
          throw Error("Folder depth exceeds safety limit.");
        SafeFile folder(path, {}, true);
        if (folder.identity().device != root.identity.device)
          return;
        auto before = SafeFile::inspect(root.path, true);
        if (before.device != root.identity.device ||
            before.inode != root.identity.inode)
          throw Error("Selected folder was replaced.");
        DIR *raw = fdopendir(dup(folder.fd()));
        if (!raw)
          throw Error("Cannot read selected directory.");
        std::unique_ptr<DIR, int (*)(DIR *)> dir(raw, closedir);
        while (auto e = readdir(raw)) {
          if (cancel)
            break;
          QString name = QFile::decodeName(e->d_name);
          if (name == "." || name == "..")
            continue;
          struct stat st{};
          if (fstatat(folder.fd(), e->d_name, &st, AT_SYMLINK_NOFOLLOW))
            continue;
          if (S_ISLNK(st.st_mode) || quint64(st.st_dev) != root.identity.device)
            continue;
          QString file = QDir(path).absoluteFilePath(name);
          if (S_ISDIR(st.st_mode)) {
            if (root.recursive)
              walk(file, depth + 1);
            continue;
          }
          if (!S_ISREG(st.st_mode) || visited.contains(file))
            continue;
          visited.insert(file);
          if (progress)
            progress(++seen, file);
          ScanItem item;
          item.track.path = file;
          try {
            auto identity = SafeFile::inspect(file);
            Decoder decoder(file, identity, 48000, &cancel);
            item.track = decoder.metadata();
            if (known.contains(file)) {
              auto old = known[file];
              item.group = old.identity == identity ? "Existing" : "Changed";
              item.selected = item.group == "Changed";
            } else {
              item.group = "New";
              for (auto old : known)
                if (fold(old.title) == fold(item.track.title) &&
                    fold(old.artist) == fold(item.track.artist) &&
                    std::abs(old.duration - item.track.duration) < 2) {
                  item.group = "Possible duplicate";
                  break;
                }
            }
          } catch (const std::exception &e) {
            if (cancel)
              break;
            item.group = "Error";
            item.error = QString::fromUtf8(e.what());
            item.selected = false;
          }
          items << item;
          if (items.size() >= 1000000)
            throw Error(
                "Scan exceeds one million files; select a smaller folder.");
        }
      };
      walk(root.path, 0);
    } catch (const std::exception &e) {
      ScanItem item;
      item.track.path = root.path;
      item.group = "Error";
      item.error = QString::fromUtf8(e.what());
      item.selected = false;
      items << item;
    }
  }
  return items;
}
} // namespace gene
