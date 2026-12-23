// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "library.h"
#include <random>
namespace gene {
enum class Shuffle {
  Off,
  Random,
  Once,
  Persistent,
  Album,
  Artist,
  Rediscovery
};
enum class Repeat { Off, One, All };
struct QueueEntry {
  QString occurrence;
  Track track;
  double resumePosition = 0;
  QJsonObject source;
  QString sourceOccurrence;
};
class Queue {
public:
  QVector<QueueEntry> entries;
  QVector<QString> remaining;
  QVector<QString> priority;
  int current = -1;
  Shuffle mode = Shuffle::Off;
  Repeat repeat = Repeat::Off;
  bool consuming = false;
  explicit Queue(quint32 seed = std::random_device{}()) : random(seed) {}
  void replace(const QVector<Track> &);
  void append(const QVector<Track> &, bool next = false);
  void prepend(const QVector<Track> &);
  void moveRows(QVector<int>, int destination);
  void clear();
  void consume(const QString &occurrence);
  void normalize();
  bool canUndo() const { return !undos.isEmpty(); }
  void move(int from, int to);
  void remove(const QVector<int> &);
  void clearUpcoming();
  void setMode(Shuffle);
  int advance(bool manual = false);
  int previous();
  void start(int index);
  void undo();
  QJsonObject save(double position) const;
  void restore(const QJsonObject &, const Library &);
  QVector<Id> saveable() const;
  int omitted() const;

private:
  std::mt19937 random;
  struct Snapshot {
    QVector<QueueEntry> entries;
    QVector<QString> remaining, priority;
    int current;
    Shuffle mode;
    Repeat repeat;
  };
  QVector<Snapshot> undos;
  void order();
  void remember();
  QJsonObject state(bool privateFiles) const;
  void applyState(const QJsonObject &);
};
QStringList shuffleNames();
} // namespace gene
