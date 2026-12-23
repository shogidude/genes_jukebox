// SPDX-License-Identifier: Apache-2.0
#include "queue.h"
#include <algorithm>
namespace gene {
QStringList shuffleNames() {
  return {"In order",           "Random",        "Shuffle Once",
          "Persistent Shuffle", "Album Shuffle", "Artist Shuffle",
          "Rediscovery"};
}
void Queue::replace(const QVector<Track> &tracks) {
  remember();
  entries.clear();
  for (auto t : tracks)
    entries << QueueEntry{QUuid::createUuid().toString(QUuid::WithoutBraces),
                          t};
  current = -1;
  order();
  if (consuming)
    normalize();
}
void Queue::remember() {
  undos << Snapshot{entries, remaining, priority, current, mode, repeat};
  qsizetype total = 0;
  for (const auto &snapshot : undos)
    total += snapshot.entries.size();
  while (undos.size() > 1 && (undos.size() > 30 || total > 250000)) {
    total -= undos.first().entries.size();
    undos.removeFirst();
  }
}
void Queue::undo() {
  if (undos.isEmpty())
    return;
  auto snapshot = undos.takeLast();
  entries = snapshot.entries;
  remaining = snapshot.remaining;
  priority = snapshot.priority;
  current = snapshot.current;
  mode = snapshot.mode;
  repeat = snapshot.repeat;
  if (consuming)
    normalize();
}
void Queue::append(const QVector<Track> &tracks, bool next) {
  if (tracks.isEmpty())
    return;
  remember();
  int at = next ? current + 1 : entries.size();
  QVector<QString> added;
  for (auto t : tracks) {
    QueueEntry e{QUuid::createUuid().toString(QUuid::WithoutBraces), t};
    entries.insert(at++, e);
    added << e.occurrence;
  }
  if (next)
    remaining = added + remaining;
  else
    remaining += added;
  if (next)
    priority = added + priority;
  else if (mode == Shuffle::Random)
    priority += added;
  if (consuming)
    normalize();
}
void Queue::normalize() {
  if (!consuming)
    return;
  mode = Shuffle::Off;
  repeat = Repeat::Off;
  current = entries.isEmpty() ? -1 : 0;
  remaining.clear();
  priority.clear();
  for (int i = 1; i < entries.size(); ++i)
    remaining << entries[i].occurrence;
}
void Queue::prepend(const QVector<Track> &tracks) {
  if (tracks.isEmpty())
    return;
  remember();
  int at = 0;
  for (const auto &track : tracks)
    entries.insert(at++,
                   {QUuid::createUuid().toString(QUuid::WithoutBraces), track});
  normalize();
}
void Queue::moveRows(QVector<int> rows, int destination) {
  std::sort(rows.begin(), rows.end());
  rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
  if (rows.isEmpty())
    return;
  if (rows.first() <= current || rows.last() >= entries.size() ||
      destination <= current || destination > entries.size())
    throw Error("Move waiting entries below the current song.");
  remember();
  QVector<QueueEntry> moving;
  int before = 0;
  for (int row : rows) {
    moving << entries[row];
    if (row < destination)
      ++before;
  }
  for (auto i = rows.crbegin(); i != rows.crend(); ++i)
    entries.removeAt(*i);
  destination -= before;
  for (const auto &entry : moving)
    entries.insert(destination++, entry);
  if (consuming)
    normalize();
  else {
    remaining.clear();
    for (int i = current + 1; i < entries.size(); ++i)
      remaining << entries[i].occurrence;
    priority = remaining;
  }
}
void Queue::clear() {
  if (entries.isEmpty())
    return;
  remember();
  entries.clear();
  remaining.clear();
  priority.clear();
  current = -1;
}
void Queue::consume(const QString &occurrence) {
  if (!consuming)
    return;
  const QString key =
      occurrence; // The caller may reference an entry being removed.
  // Finished entries are removed from manual undo snapshots as well.
  for (int i = entries.size() - 1; i >= 0; --i)
    if (entries[i].occurrence == key)
      entries.removeAt(i);
  for (auto &snapshot : undos)
    for (int i = snapshot.entries.size() - 1; i >= 0; --i)
      if (snapshot.entries[i].occurrence == key)
        snapshot.entries.removeAt(i);
  normalize();
}
void Queue::move(int from, int to) {
  if (from <= current || to <= current || from < 0 || to < 0 ||
      from >= entries.size() || to >= entries.size())
    throw Error("Only future queue entries can be moved.");
  remember();
  entries.move(from, to);
  remaining.clear();
  for (int i = current + 1; i < entries.size(); ++i)
    remaining << entries[i].occurrence;
  priority = remaining;
}
void Queue::remove(const QVector<int> &positions) {
  if (positions.isEmpty())
    return;
  remember();
  auto sorted = positions;
  std::sort(sorted.begin(), sorted.end(), std::greater<int>());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  for (int i : sorted) {
    if (i < 0 || (!consuming && i <= current) || i >= entries.size())
      continue;
    remaining.removeAll(entries[i].occurrence);
    priority.removeAll(entries[i].occurrence);
    entries.removeAt(i);
  }
  if (consuming)
    normalize();
}
void Queue::clearUpcoming() {
  QVector<int> rows;
  for (int i = current + 1; i < entries.size(); ++i)
    rows << i;
  remove(rows);
}
void Queue::setMode(Shuffle s) {
  if (consuming) {
    normalize();
    return;
  }
  mode = s;
  order();
  if (current >= 0)
    remaining.removeAll(entries[current].occurrence);
}
void Queue::order() {
  remaining.clear();
  priority.clear();
  QVector<int> indices;
  for (int i = 0; i < entries.size(); ++i)
    indices << i;
  if (mode == Shuffle::Once || mode == Shuffle::Persistent ||
      mode == Shuffle::Artist || mode == Shuffle::Rediscovery)
    std::shuffle(indices.begin(), indices.end(), random);
  if (mode == Shuffle::Album) {
    QMap<QString, QVector<int>> groups;
    QStringList keys;
    for (int i : indices) {
      QString k = entries[i].track.album.isEmpty()
                      ? entries[i].occurrence
                      : entries[i].track.releaseKey;
      if (!groups.contains(k))
        keys << k;
      groups[k] << i;
    }
    std::shuffle(keys.begin(), keys.end(), random);
    indices.clear();
    for (auto k : keys) {
      auto g = groups[k];
      std::stable_sort(g.begin(), g.end(), [&](int a, int b) {
        auto &x = entries[a].track;
        auto &y = entries[b].track;
        return std::tie(x.disc, x.track) < std::tie(y.disc, y.track);
      });
      indices += g;
    }
  }
  if (mode == Shuffle::Artist) {
    QVector<int> ordered;
    QString last = current >= 0 ? entries[current].track.artist : QString();
    while (!indices.isEmpty()) {
      int found = 0;
      for (int i = 0; i < indices.size(); ++i)
        if (entries[indices[i]].track.artist != last) {
          found = i;
          break;
        }
      int n = indices.takeAt(found);
      ordered << n;
      last = entries[n].track.artist;
    }
    indices = ordered;
  }
  if (mode == Shuffle::Rediscovery) {
    bool history = false;
    for (auto e : entries)
      if (e.track.plays)
        history = true;
    if (history) {
      QVector<std::pair<double, int>> keys;
      std::uniform_real_distribution<double> u(0.000001, 1);
      double now = QDateTime::currentSecsSinceEpoch();
      for (int i : indices) {
        auto &t = entries[i].track;
        double age =
            t.lastPlayed ? std::max(1.0, (now - t.lastPlayed) / 86400) : 365;
        double weight = (1 + std::min(age, 365.0) / 30) / (1 + t.plays);
        keys << std::make_pair(-std::log(u(random)) / weight, i);
      }
      std::sort(keys.begin(), keys.end());
      indices.clear();
      for (auto k : keys)
        indices << k.second;
    }
  }
  for (int i : indices)
    remaining << entries[i].occurrence;
}
void Queue::start(int i) {
  if (i < 0 || i >= entries.size()) {
    current = -1;
    return;
  }
  if (consuming) {
    if (i > 0) {
      remember();
      entries.move(i, 0);
    }
    normalize();
    return;
  }
  current = i;
  priority.removeAll(entries[i].occurrence);
  if (mode == Shuffle::Off) {
    remaining.clear();
    for (int n = i + 1; n < entries.size(); ++n)
      remaining << entries[n].occurrence;
  } else
    remaining.removeAll(entries[i].occurrence);
}
int Queue::advance(bool manual) {
  if (consuming) {
    if (!entries.isEmpty())
      consume(entries.first().occurrence);
    return current;
  }
  if (entries.isEmpty())
    return current = -1;
  while (!priority.isEmpty()) {
    auto id = priority.takeFirst();
    remaining.removeAll(id);
    for (int i = 0; i < entries.size(); ++i)
      if (entries[i].occurrence == id)
        return current = i;
  }
  if (repeat == Repeat::One && !manual && current >= 0)
    return current;
  if (mode == Shuffle::Random)
    return current = int(std::uniform_int_distribution<size_t>(
               0, entries.size() - 1)(random));
  if (remaining.isEmpty()) {
    if (repeat == Repeat::All) {
      order();
    } else
      return -1;
  }
  if (remaining.isEmpty())
    return -1;
  QString id = remaining.takeFirst();
  for (int i = 0; i < entries.size(); ++i)
    if (entries[i].occurrence == id)
      return current = i;
  return advance(manual);
}
int Queue::previous() {
  if (consuming)
    return current;
  if (entries.isEmpty())
    return -1;
  start(std::max(0, current - 1));
  return current;
}
QJsonObject Queue::state(bool privateFiles) const {
  QJsonArray a;
  QSet<QString> allowed;
  for (auto e : entries)
    if (privateFiles || e.track.id > 0) {
      a << QJsonObject{{"occurrence", e.occurrence},
                       {"track", privateFiles
                                     ? e.track.json()
                                     : QJsonObject{{"id", e.track.id}}},
                       {"resume", e.resumePosition},
                       {"source", e.source},
                       {"sourceOccurrence", e.sourceOccurrence}};
      allowed.insert(e.occurrence);
    }
  QJsonArray rest;
  for (auto id : remaining)
    if (allowed.contains(id))
      rest << id;
  QJsonArray preferred;
  for (auto id : priority)
    if (allowed.contains(id))
      preferred << id;
  QString selected = current >= 0 && current < entries.size()
                         ? entries[current].occurrence
                         : QString();
  return {{"entries", a},
          {"remaining", rest},
          {"priority", preferred},
          {"current", allowed.contains(selected) ? selected : QString()},
          {"mode", int(mode)},
          {"repeat", int(repeat)},
          {"consuming", consuming}};
}
QJsonObject Queue::save(double position) const {
  auto o = state(false);
  QJsonArray a;
  QJsonArray contexts;
  QHash<QByteArray, int> contextIds;
  for (auto v : o["entries"].toArray()) {
    auto e = v.toObject();
    auto t = e["track"].toObject();
    e["track"] = QJsonObject{{"id", t["id"]}};
    auto source = e["source"].toObject();
    auto bytes = QJsonDocument(source).toJson(QJsonDocument::Compact);
    if (!contextIds.contains(bytes)) {
      contextIds[bytes] = contexts.size();
      contexts << source;
    }
    e["source"] = contextIds[bytes];
    if (e["resume"].toDouble() == 0)
      e.remove("resume");
    if (e["sourceOccurrence"].toString().isEmpty())
      e.remove("sourceOccurrence");
    a << e;
  }
  o["entries"] = a;
  if (consuming) {
    o.remove("remaining");
    o.remove("priority");
  }
  o["contexts"] = contexts;
  o["position"] = o["current"].toString().isEmpty() ? 0 : position;
  return o;
}
void Queue::applyState(const QJsonObject &o) {
  entries.clear();
  for (auto v : o["entries"].toArray()) {
    auto e = v.toObject();
    auto contexts = o["contexts"].toArray();
    int contextIndex = e["source"].toInt(-1);
    auto source = e["source"].isObject() ? e["source"].toObject()
                  : contextIndex >= 0 && contextIndex < contexts.size()
                      ? contexts[contextIndex].toObject()
                      : QJsonObject{};
    entries << QueueEntry{e["occurrence"].toString(),
                          Track::fromJson(e["track"].toObject()),
                          std::max(0.0, e["resume"].toDouble()), source,
                          e["sourceOccurrence"].toString()};
  }
  remaining.clear();
  for (auto v : o["remaining"].toArray())
    remaining << v.toString();
  priority.clear();
  for (auto v : o["priority"].toArray())
    priority << v.toString();
  current = -1;
  for (int i = 0; i < entries.size(); ++i)
    if (entries[i].occurrence == o["current"].toString())
      current = i;
  mode = Shuffle(std::clamp(o["mode"].toInt(), 0, 6));
  repeat = Repeat(std::clamp(o["repeat"].toInt(), 0, 2));
  if (consuming)
    normalize();
}
void Queue::restore(const QJsonObject &o, const Library &db) {
  applyState(o);
  auto selected = current >= 0 ? entries[current].occurrence : QString{};
  QHash<Id, Track> tracks;
  for (int i = entries.size() - 1; i >= 0; --i) {
    try {
      auto id = entries[i].track.id;
      if (!tracks.contains(id))
        tracks[id] = db.track(id);
      entries[i].track = tracks[id];
    } catch (const Error &) {
      entries.removeAt(i);
    }
  }
  current = -1;
  for (int i = 0; i < entries.size(); ++i)
    if (entries[i].occurrence == selected)
      current = i;
  if (consuming)
    normalize();
  if (current >= 0 && entries[current].occurrence == o["current"].toString())
    entries[current].resumePosition = std::max(0.0, o["position"].toDouble());
  undos.clear();
}
QVector<Id> Queue::saveable() const {
  QVector<Id> ids;
  for (auto e : entries)
    if (e.track.id > 0)
      ids << e.track.id;
  return ids;
}
int Queue::omitted() const {
  int n = 0;
  for (auto e : entries)
    if (e.track.id <= 0)
      ++n;
  return n;
}
} // namespace gene
