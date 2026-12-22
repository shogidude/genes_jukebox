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
}
void Queue::remember() {
  undos << state(true);
  if (undos.size() > 30)
    undos.removeFirst();
}
void Queue::undo() {
  if (!undos.isEmpty())
    applyState(undos.takeLast());
}
void Queue::append(const QVector<Track> &tracks, bool next) {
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
  remember();
  auto sorted = positions;
  std::sort(sorted.begin(), sorted.end(), std::greater<int>());
  for (int i : sorted) {
    if (i <= current || i >= entries.size())
      continue;
    remaining.removeAll(entries[i].occurrence);
    priority.removeAll(entries[i].occurrence);
    entries.removeAt(i);
  }
}
void Queue::clearUpcoming() {
  QVector<int> rows;
  for (int i = current + 1; i < entries.size(); ++i)
    rows << i;
  remove(rows);
}
void Queue::setMode(Shuffle s) {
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
      a << QJsonObject{{"occurrence", e.occurrence}, {"track", e.track.json()}};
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
          {"repeat", int(repeat)}};
}
QJsonObject Queue::save(double position) const {
  auto o = state(false);
  QJsonArray a;
  for (auto v : o["entries"].toArray()) {
    auto e = v.toObject();
    auto t = e["track"].toObject();
    e["track"] = QJsonObject{{"id", t["id"]}};
    a << e;
  }
  o["entries"] = a;
  o["position"] = o["current"].toString().isEmpty() ? 0 : position;
  return o;
}
void Queue::applyState(const QJsonObject &o) {
  entries.clear();
  for (auto v : o["entries"].toArray()) {
    auto e = v.toObject();
    entries << QueueEntry{e["occurrence"].toString(),
                          Track::fromJson(e["track"].toObject())};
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
}
void Queue::restore(const QJsonObject &o, const Library &db) {
  applyState(o);
  for (auto &e : entries)
    e.track = db.track(e.track.id);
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
