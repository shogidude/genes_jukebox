// SPDX-License-Identifier: Apache-2.0
#include "mainwindow.h"
#include <algorithm>

namespace gene {
void MainWindow::syncPlaybackPosition() {
  int item = audio.currentItem();
  if (item < 0 || item >= plan.size())
    return;
  auto &q = activeQueue();
  for (int i = 0; i < q.entries.size(); ++i)
    if (q.entries[i].occurrence == plan[item].occurrence) {
      if (playingNow) {
        // Failed entries may have been skipped before the UI timer observed it.
        while (i-- > 0)
          q.consume(q.entries.first().occurrence);
        q.normalize();
        q.entries[0].resumePosition = audio.position();
      } else {
        q.start(i);
        QSet<QString> heard;
        for (int before = 0; before <= item; ++before)
          heard.insert(plan[before].occurrence);
        q.remaining.removeIf(
            [&](const QString &key) { return heard.contains(key); });
        q.priority.removeIf(
            [&](const QString &key) { return heard.contains(key); });
        directPosition = audio.position();
        directVisit = visits.value(item);
      }
      break;
    }
}

void MainWindow::switchSource(bool useNow) {
  if (playingNow == useNow)
    return;
  audio.pause();
  flushEvents();
  syncPlaybackPosition();
  playingNow = useNow;
  wasPlaying = false;
  stopBoundary = false;
  completedOccurrences.clear();
  auto &q = activeQueue();
  double position =
      useNow ? (q.entries.isEmpty() ? 0 : q.entries[0].resumePosition)
             : directPosition;
  rebuildPlan(false, position, false);
  if (!useNow && !directVisit.isEmpty() && !plan.isEmpty())
    visits[0] = directVisit;
  refreshQueue();
}

void MainWindow::addToNowPlaying(bool all, bool immediate, bool next) {
  if (view == "Now Playing")
    return;
  QVector<Track> tracks;
  QStringList keys;
  QSet<int> rows;
  if (!all)
    for (const auto &index : table->selectionModel()->selectedRows())
      rows.insert(index.row());
  for (int row = 0; row < model->rowCount(); ++row)
    if (all || rows.contains(row)) {
      tracks << model->at(row);
      keys << model->keys.value(row);
    }
  if (tracks.isEmpty())
    return;
  auto source = browseState(false);
  source["label"] = viewHeading->text();
  addQueueTracks(tracks, source, keys, immediate, next);
}

void MainWindow::addQueueTracks(const QVector<Track> &tracks,
                                const QJsonObject &source,
                                const QStringList &keys, bool immediate,
                                bool next) {
  if (tracks.isEmpty())
    return;
  bool empty = nowQueue.entries.isEmpty();
  const bool running = audio.playing();
  if (playingNow) {
    audio.pause();
    flushEvents();
    syncPlaybackPosition();
  }
  empty = nowQueue.entries.isEmpty();
  if (immediate)
    switchSource(true);
  int at = immediate                             ? 0
           : next && !nowQueue.entries.isEmpty() ? 1
                                                 : nowQueue.entries.size();
  if (immediate)
    nowQueue.prepend(tracks);
  else
    nowQueue.append(tracks, next);
  for (int i = 0; i < tracks.size(); ++i) {
    auto &entry = nowQueue.entries[at + i];
    if (entry.track.id > 0) {
      entry.source = source;
      entry.sourceOccurrence = keys.value(i);
    }
  }
  if (immediate || (empty && !running)) {
    switchSource(true);
    startQueue(0, true, nowQueue.entries[0].resumePosition);
  } else if (playingNow) {
    rebuildPlan(running, nowQueue.entries[0].resumePosition);
  }
  refreshQueue();
  persistPlayback();
  status->setText(
      QString("Added %1 song(s) to Now Playing.").arg(tracks.size()));
  undoAddition->setVisible(nowQueue.canUndo());
}

void MainWindow::resumeNowPlaying() {
  if (nowQueue.entries.isEmpty())
    return;
  if (playingNow && audio.playing()) {
    audio.pause();
    wasPlaying = false;
    flushEvents();
    syncPlaybackPosition();
  } else {
    switchSource(true);
    startQueue(0, true, nowQueue.entries[0].resumePosition);
  }
  refreshQueue();
  persistPlayback();
}

void MainWindow::editNowPlaying(const QString &operation, int destination,
                                QVector<int> rows) {
  if (rows.isEmpty() && view == "Now Playing")
    for (const auto &index : table->selectionModel()->selectedRows())
      rows << index.row();
  QStringList selectedKeys;
  for (int row : rows)
    if (row >= 0 && row < nowQueue.entries.size())
      selectedKeys << nowQueue.entries[row].occurrence;
  const bool running = playingNow && audio.playing();
  if (playingNow) {
    audio.pause();
    flushEvents();
    syncPlaybackPosition();
  }
  QString oldHead =
      nowQueue.entries.isEmpty() ? QString() : nowQueue.entries[0].occurrence;
  double oldPosition =
      nowQueue.entries.isEmpty() ? 0 : nowQueue.entries[0].resumePosition;
  rows.clear();
  for (int i = 0; i < nowQueue.entries.size(); ++i)
    if (selectedKeys.contains(nowQueue.entries[i].occurrence))
      rows << i;
  if (operation == "remove")
    nowQueue.remove(rows);
  else if (operation == "clear")
    nowQueue.clear();
  else if (operation == "undo")
    nowQueue.undo();
  else if (!rows.isEmpty()) {
    std::sort(rows.begin(), rows.end());
    if (operation == "up")
      destination = rows.first() - 1;
    else if (operation == "down")
      destination = rows.last() + 2;
    try {
      nowQueue.moveRows(rows, destination);
    } catch (...) {
      if (running)
        audio.play();
      throw;
    }
  }
  if (playingNow) {
    bool same = !nowQueue.entries.isEmpty() &&
                nowQueue.entries[0].occurrence == oldHead;
    double position = nowQueue.entries.isEmpty() ? 0
                      : same                     ? oldPosition
                             : nowQueue.entries[0].resumePosition;
    rebuildPlan(running, position, same);
  }
  refreshQueue();
  if (view == "Now Playing" && operation != "remove" && operation != "clear") {
    QJsonArray selection;
    for (const auto &key : selectedKeys)
      selection << key;
    restoreBrowseSelection({{"selection", selection},
                            {"scroll", table->verticalScrollBar()->value()}});
  }
  persistPlayback();
}

void MainWindow::startDirect(const QVector<Id> &ids, Id playlist, QString name,
                             const QVector<Id> &sources) {
  if (ids.isEmpty())
    return;
  switchSource(false);
  audio.pause();
  flushEvents();
  directQueue.replace(db.tracks(ids));
  directPlaylist = playlist;
  directName = name.isEmpty() ? (playlist ? db.playlist(playlist).name
                                          : "Selected playlists")
                              : name;
  directSource = browseState(false);
  directSource["label"] = directName;
  if (playlist) {
    directSource["view"] = "Playlist";
    directSource["playlist"] = playlist;
    directQueue.mode = Shuffle(
        db.setting("playlistShuffle/" + QString::number(playlist), 0).toInt());
    directQueue.repeat = Repeat(
        db.setting("playlistRepeat/" + QString::number(playlist), 0).toInt());
    directQueue.setMode(directQueue.mode);
  }
  if (!playlist) {
    directQueue.setMode(Shuffle::Off);
    directQueue.repeat = Repeat::Off;
  }
  auto keys = playlist ? playlistRowKeys(playlist) : QStringList{};
  for (int i = 0; i < directQueue.entries.size(); ++i) {
    directQueue.entries[i].source = directSource;
    directQueue.entries[i].sourceOccurrence = keys.value(i);
  }
  if (!sources.isEmpty()) {
    int offset = 0;
    for (Id source : sources) {
      auto keys = playlistRowKeys(source);
      QJsonObject context{{"view", "Playlist"},
                          {"playlist", source},
                          {"scope", 1},
                          {"sort", -1},
                          {"label", db.playlist(source).name}};
      for (const auto &key : keys)
        if (offset < directQueue.entries.size()) {
          directQueue.entries[offset].source = context;
          directQueue.entries[offset++].sourceOccurrence = key;
        }
    }
  }
  directPosition = 0;
  directVisit.clear();
  startQueue(directQueue.advance());
  persistPlayback();
}

void MainWindow::updatePlaybackMarkers() {
  int item = audio.currentItem();
  Id id = -1;
  QString key;
  if (item >= 0 && item < plan.size() &&
      !completedOccurrences.contains(plan[item].occurrence)) {
    const auto &entry = plan[item];
    id = entry.track.id;
    if (view == "Now Playing")
      key = playingNow ? entry.occurrence : "inactive-queue";
    else if (!playingNow && playlistId &&
             playlistId == entry.source["playlist"].toInteger())
      key = entry.sourceOccurrence;
  }
  model->setPlayback(id, key, audio.playing(), queuedCounts);
  QString label = playingNow ? "Now Playing" : directName;
  playbackSource->setText((audio.playing() ? "Playing: " : "Paused: ") + label);
  if (activeQueue().entries.isEmpty())
    playbackSource->setText(label + " · empty");
  auto top = sidebar->topLevelItemCount() ? sidebar->topLevelItem(0) : nullptr;
  if (top && top->data(0, Qt::UserRole).toString() == "Now Playing") {
    top->setText(0, QString("Now Playing (%1)").arg(nowQueue.entries.size()));
    top->setIcon(0, playingNow && audio.playing()
                        ? style()->standardIcon(QStyle::SP_MediaPlay)
                        : QIcon());
    top->setToolTip(0,
                    playingNow && audio.playing()
                        ? "Playing this queue"
                        : "Saved queue; opening it does not change playback");
  }
  returnSource->setEnabled(item >= 0 && item < plan.size() &&
                           plan[item].track.id > 0 &&
                           plan[item].source.contains("view"));
}

void MainWindow::updateViewControls() {
  bool isQueue = view == "Now Playing";
  libraryActions->setVisible(!isQueue);
  queueActions->setVisible(isQueue);
  int count = table->selectionModel()->selectedRows().size();
  addAll->setText(
      QString("Add All to Now Playing (%1)").arg(model->rowCount()));
  addSelected->setText(QString("Add Selected to Now Playing (%1)").arg(count));
  addAll->setEnabled(!isQueue && model->rowCount());
  addSelected->setEnabled(!isQueue && count);
  resumeQueue->setEnabled(!nowQueue.entries.isEmpty());
  resumeQueue->setText(playingNow && audio.playing() ? "Pause Now Playing"
                                                     : "Resume Now Playing");
  removeQueue->setEnabled(isQueue && count);
  clearQueue->setEnabled(!nowQueue.entries.isEmpty());
  undoQueue->setEnabled(nowQueue.canUndo());
  bool movable = count > 0;
  int first = model->rowCount(), last = -1;
  for (const auto &index : table->selectionModel()->selectedRows()) {
    first = qMin(first, index.row());
    last = qMax(last, index.row());
  }
  movable &= isQueue && first > 0;
  queueUp->setEnabled(movable && first > 1);
  queueDown->setEnabled(movable && last + 1 < model->rowCount());
  auto resumePlaylist = findChild<QPushButton *>("resumePlaylist");
  resumePlaylist->setVisible(!isQueue && playlistId &&
                             playlistId == directPlaylist && playingNow &&
                             !directQueue.entries.isEmpty());
  if (actions.contains("Resume Playlist"))
    actions["Resume Playlist"]->setEnabled(!directQueue.entries.isEmpty());
  for (auto name :
       {"Remove from Now Playing", "Clear Now Playing", "Undo Queue Edit",
        "Move Queue Selection Up", "Move Queue Selection Down"})
    if (actions.contains(name))
      actions[name]->setVisible(isQueue);
  if (actions.contains("Remove from Now Playing"))
    actions["Remove from Now Playing"]->setEnabled(count);
  if (actions.contains("Undo Queue Edit"))
    actions["Undo Queue Edit"]->setEnabled(nowQueue.canUndo());
  if (actions.contains("Move Queue Selection Up"))
    actions["Move Queue Selection Up"]->setEnabled(queueUp->isEnabled());
  if (actions.contains("Move Queue Selection Down"))
    actions["Move Queue Selection Down"]->setEnabled(queueDown->isEnabled());
  undoAddition->setVisible(nowQueue.canUndo());
  for (auto name : {"Remove from Playlist", "Move Playlist Entry Up",
                    "Move Playlist Entry Down"})
    if (actions.contains(name))
      actions[name]->setEnabled(!isQueue && playlistId && count);
  for (auto name : {"Play Next", "Play Last"})
    if (actions.contains(name))
      actions[name]->setEnabled(!isQueue && count);
  if (actions.contains("Play Selected"))
    actions["Play Selected"]->setEnabled(count > 0);
  shuffle->setEnabled(!playingNow);
  repeat->setEnabled(!playingNow);
  shuffle->setToolTip(playingNow ? "Shuffle is available for normal playlists."
                                 : QString());
  repeat->setToolTip(playingNow ? "Repeat is available for normal playlists."
                                : QString());
  if (actions.contains("A–B Repeat…"))
    actions["A–B Repeat…"]->setEnabled(!playingNow);
  for (auto name : {"Add Song to Now Playing", "Add Selected to Now Playing"})
    if (actions.contains(name)) {
      actions[name]->setVisible(!isQueue);
      actions[name]->setEnabled(
          !isQueue && (QString(name) == "Add Song to Now Playing" ? count == 1
                                                                  : count > 0));
    }
  if (actions.contains("Add All to Now Playing"))
    actions["Add All to Now Playing"]->setEnabled(!isQueue &&
                                                  model->rowCount());
}

void MainWindow::refreshQueue() {
  queuedCounts.clear();
  for (const auto &entry : nowQueue.entries)
    if (entry.track.id > 0)
      ++queuedCounts[entry.track.id];
  if (view == "Now Playing") {
    auto state = browseState();
    model->setEntries(nowQueue.entries);
    restoreBrowseSelection(state);
    viewHeading->setText(
        "Now Playing · entries leave the queue after playback");
    status->setText(
        nowQueue.entries.isEmpty()
            ? "Now Playing is empty. Add songs from the library or a playlist."
            : QString("%1 queued occurrence(s)").arg(nowQueue.entries.size()));
  }
  {
    QSignalBlocker a(shuffle), b(repeat);
    shuffle->setCurrentIndex(int(activeQueue().mode));
    repeat->setCurrentIndex(int(activeQueue().repeat));
  }
  updateViewControls();
  updatePlaybackMarkers();
}

QJsonObject MainWindow::sessionState() {
  syncPlaybackPosition();
  double nowPosition =
      nowQueue.entries.isEmpty() ? 0 : nowQueue.entries[0].resumePosition;
  double otherPosition = directPosition;
  int item = audio.currentItem();
  if (item >= 0 && item < plan.size()) {
    if (playingNow && !nowQueue.entries.isEmpty() &&
        nowQueue.entries[0].occurrence == plan[item].occurrence)
      nowPosition = audio.position();
    else if (!playingNow)
      otherPosition = audio.position();
  }
  auto direct = directQueue.save(otherPosition);
  direct["playlist"] = directPlaylist;
  direct["name"] = directName;
  direct["source"] = directSource;
  if (!playingNow && item >= 0 && item < plan.size() && plan[item].track.id > 0)
    direct["visit"] = visits.value(item);
  else if (!directVisit.isEmpty())
    direct["visit"] = directVisit;
  return {{"version", 2},
          {"nowPlaying", nowQueue.save(nowPosition)},
          {"direct", direct},
          {"active", playingNow ? "now" : "direct"}};
}

void MainWindow::persistPlayback() {
  if (!db.readOnly() && !db.setting("historyPaused", false).toBool())
    db.setSetting("automaticSession", sessionState());
}

void MainWindow::restorePlayback(const QJsonObject &session, bool startup) {
  audio.pause();
  flushEvents();
  if (session["version"].toInt() >= 2) {
    nowQueue.restore(session["nowPlaying"].toObject(), db);
    auto direct = session["direct"].toObject();
    directQueue.restore(direct, db);
    directPosition = direct["position"].toDouble();
    directVisit = direct["visit"].toString();
    directPlaylist = direct["playlist"].toInteger();
    directName = direct["name"].toString("Playlist");
    directSource = direct["source"].toObject();
    playingNow = session["active"].toString() != "direct";
  } else {
    nowQueue.restore({}, db);
    directPlaylist = 0;
    directSource = {};
    // Older non-consuming sessions retain their order and playback modes.
    directQueue.restore(session, db);
    directPosition = session["position"].toDouble();
    directVisit = session["visit"].toString();
    directName = "Previous session";
    playingNow = false;
  }
  if (startup && !nowQueue.entries.isEmpty())
    playingNow = true;
  rebuildPlan(false,
              playingNow ? (nowQueue.entries.isEmpty()
                                ? 0
                                : nowQueue.entries[0].resumePosition)
                         : directPosition,
              false);
  if (!playingNow && !directVisit.isEmpty() && !plan.isEmpty())
    visits[0] = directVisit;
  if (startup && !nowQueue.entries.isEmpty())
    navigate("Now Playing");
  refreshQueue();
}
} // namespace gene
