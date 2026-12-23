// SPDX-License-Identifier: Apache-2.0
#include "mainwindow.h"
#include "rules.h"

namespace gene {
namespace {
QString facetText(QListWidget *list) {
  return list->currentRow() > 0 && list->currentItem()
             ? list->currentItem()->text()
             : QString();
}
} // namespace

Query MainWindow::filteredQuery(bool includeGroup, bool includeFacets) const {
  auto query = searchQuery(search->text());
  if (!search->text().isEmpty() && scope->currentIndex() == 0)
    return query;
  auto base = viewQuery(includeGroup);
  query.where += " AND (" + base.where + ")";
  query.parameters += base.parameters;
  QVector<Id> allowed;
  bool restricted = false;
  if (playlistId) {
    allowed = db.resolve(playlistId);
    restricted = true;
  } else if (!collection.isEmpty()) {
    allowed = db.collectionTracks(collection);
    restricted = true;
  } else if (view == "Album Collections") {
    restricted = true;
    if (includeGroup && browseFiltered)
      allowed = db.collectionTracks(browseValue);
    else
      for (const auto &name : alphabeticallySorted(db.collections().keys()))
        allowed += db.collectionTracks(name);
  }
  if (restricted) {
    query.where += " AND id IN (SELECT value FROM json_each(?))";
    query.parameters << QString::fromUtf8(
        QJsonDocument(idsJson(allowed)).toJson(QJsonDocument::Compact));
  }
  if (view == "Folder" && !indexedFolder.isEmpty()) {
    auto prefix = QDir::cleanPath(indexedFolder) + "/";
    query.where += " AND substr(path,1,length(?))=?";
    query.parameters << prefix << prefix;
  }
  if (includeFacets) {
    for (auto pair : {std::pair{genres, QString("genre")},
                      std::pair{artists, QString("artist")},
                      std::pair{albums, QString("album")}}) {
      if ((pair.first == albums && view == "Albums") ||
          (pair.first == artists && view == "Artists"))
        continue;
      auto text = facetText(pair.first);
      if (!text.isEmpty()) {
        query.where +=
            " AND gene_fold(json_extract(data,'$." + pair.second + "'))=?";
        query.parameters << fold(text);
      }
    }
  }
  if (!year->text().isEmpty()) {
    auto years = searchQuery("year:" + year->text());
    query.where += " AND (" + years.where + ")";
    query.parameters += years.parameters;
  }
  if (!folder->text().isEmpty()) {
    auto prefix = QDir::cleanPath(folder->text()) + "/";
    query.where += " AND substr(path,1,length(?))=?";
    query.parameters << prefix << prefix;
  }
  return query;
}

QJsonObject MainWindow::browseState(bool selections) const {
  QJsonObject state{{"view", view},
                    {"playlist", playlistId},
                    {"collection", collection},
                    {"indexedFolder", indexedFolder},
                    {"group", browseValue},
                    {"groupSelected", browseFiltered},
                    {"search", search->text()},
                    {"scope", scope->currentIndex()},
                    {"year", year->text()},
                    {"folder", folder->text()},
                    {"genre", facetText(genres)},
                    {"artist", facetText(artists)},
                    {"album", facetText(albums)},
                    {"sort", sortColumn},
                    {"descending", sortOrder == Qt::DescendingOrder},
                    {"splitAlbums", splitAlbumsByArtist->isChecked()}};
  if (selections) {
    QJsonArray keys;
    for (const auto &row : table->selectionModel()->selectedRows())
      keys << model->keys.value(row.row());
    state["selection"] = keys;
    state["scroll"] = table->verticalScrollBar()->value();
  }
  return state;
}

void MainWindow::rememberBrowse() {
  if (!restoringBrowse)
    browseStates[viewKey()] = browseState();
}

void MainWindow::applyBrowse(const QJsonObject &state) {
  restoringBrowse = true;
  QSignalBlocker a(search), b(scope), c(year), d(folder), e(genres), f(artists),
      g(albums), h(splitAlbumsByArtist);
  view = state["view"].toString("Music");
  playlistId = state["playlist"].toInteger();
  collection = state["collection"].toString();
  indexedFolder = state["indexedFolder"].toString();
  if (playlistId) {
    try {
      db.playlist(playlistId);
    } catch (const Error &) {
      playlistId = 0;
      view = "Music";
    }
  }
  browseValue = state["group"].toString();
  browseFiltered = state["groupSelected"].toBool();
  search->setText(state["search"].toString());
  scope->setCurrentIndex(state["scope"].toInt(view == "Music" ? 0 : 1));
  year->setText(state["year"].toString());
  folder->setText(state["folder"].toString());
  for (auto pair : {std::pair{genres, "genre"}, std::pair{artists, "artist"},
                    std::pair{albums, "album"}}) {
    pair.first->clear();
    pair.first->addItem("All");
    auto text = state[pair.second].toString();
    if (!text.isEmpty()) {
      pair.first->addItem(text);
      pair.first->setCurrentRow(1);
    } else
      pair.first->setCurrentRow(0);
  }
  sortColumn = state["sort"].toInt(-1);
  sortOrder =
      state["descending"].toBool() ? Qt::DescendingOrder : Qt::AscendingOrder;
  if (state.contains("splitAlbums"))
    splitAlbumsByArtist->setChecked(state["splitAlbums"].toBool());
  table->horizontalHeader()->setSortIndicatorShown(sortColumn >= 0 &&
                                                   view != "Now Playing");
  if (sortColumn >= 0)
    table->horizontalHeader()->setSortIndicator(sortColumn, sortOrder);
  filterTimer.stop();
  facetTimer.stop();
  searching = false;
  beforeSearch.clear();
  restoringBrowse = false;
}

void MainWindow::restoreBrowseSelection(const QJsonObject &state) {
  QSet<QString> selected;
  for (const auto &key : state["selection"].toArray())
    selected.insert(key.toString());
  if (selected.isEmpty() && state["scroll"].toInt() == 0) {
    table->selectionModel()->clearSelection();
    table->verticalScrollBar()->setValue(0);
    return;
  }
  QItemSelection selection;
  for (int i = 0; i < model->keys.size(); ++i)
    if (selected.contains(model->keys[i]))
      selection.select(model->index(i, 0),
                       model->index(i, model->columnCount() - 1));
  table->selectionModel()->select(selection,
                                  QItemSelectionModel::ClearAndSelect |
                                      QItemSelectionModel::Rows);
  table->doItemsLayout();
  table->verticalScrollBar()->setValue(state["scroll"].toInt());
}

void MainWindow::navigate(QString destination, Id playlist, QString detail) {
  auto same = view == destination && playlistId == playlist &&
              (destination != "Collection" || collection == detail) &&
              (destination != "Folder" || indexedFolder == detail);
  if (same) {
    revealPlaying();
    return;
  }
  rememberBrowse();
  saveLayout();
  view = destination;
  playlistId = playlist;
  collection = destination == "Collection" ? detail : QString();
  indexedFolder = destination == "Folder" ? detail : QString();
  auto key = viewKey();
  QJsonObject initial{{"view", view},
                      {"playlist", playlistId},
                      {"collection", collection},
                      {"indexedFolder", indexedFolder},
                      {"scope", view == "Music" ? 0 : 1},
                      {"sort", -1}};
  auto state = browseStates.value(key, initial);
  restoreLayout();
  if (!browseStates.contains(key)) {
    state["sort"] = sortColumn;
    state["descending"] = sortOrder == Qt::DescendingOrder;
  }
  applyBrowse(state);
  syncSidebarSelection();
  filter();
  restoreBrowseSelection(state);
  revealPlaying();
}

QStringList MainWindow::playlistRowKeys(Id id) const {
  QStringList keys;
  if (db.playlist(id).smart) {
    for (Id track : db.resolve(id))
      keys << QString("track:%1:0").arg(track);
  } else {
    auto revision =
        db.sql("SELECT coalesce(max(id),0) FROM versions WHERE playlist_id=?",
               {id})[0][0]
            .toLongLong();
    for (const auto &row : db.sql(
             "SELECT id FROM occurrences WHERE playlist_id=? ORDER BY position",
             {id}))
      keys << QString("playlist:%1:revision:%2:occurrence:%3")
                  .arg(id)
                  .arg(revision)
                  .arg(row[0].toLongLong());
  }
  return keys;
}

void MainWindow::revealPlaying() {
  int item = audio.currentItem();
  if (item < 0 || item >= plan.size())
    return;
  const auto entry = plan[item];
  QString key;
  if (view == "Now Playing" && playingNow)
    key = entry.occurrence;
  else if (view == "Playlist" && !playingNow &&
           playlistId == entry.source["playlist"].toInteger())
    key = entry.sourceOccurrence;
  else
    return;
  if (key.isEmpty())
    return;
  int row = model->keys.indexOf(key);
  bool cleared = false;
  if (row < 0 && view == "Playlist") {
    clearViewFilters();
    filter();
    row = model->keys.indexOf(key);
    cleared = true;
  }
  if (row >= 0) {
    table->selectionModel()->setCurrentIndex(
        model->index(row, 0),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    table->doItemsLayout();
    table->scrollTo(model->index(row, 0), QAbstractItemView::PositionAtCenter);
    if (cleared)
      status->setText(
          "Filters cleared to reveal the currently playing playlist entry.");
  } else
    status->setText("This playlist changed since playback started; playback "
                    "continues from its saved list.");
}

void MainWindow::returnToSource() {
  int item = audio.currentItem();
  if (item < 0 || item >= plan.size() || plan[item].track.id <= 0)
    return;
  const auto entry = plan[item];
  if (!entry.source.contains("view"))
    return;
  rememberBrowse();
  saveLayout();
  applyBrowse(entry.source);
  syncSidebarSelection();
  filter();
  int row = model->keys.indexOf(entry.sourceOccurrence);
  if (row < 0)
    row = model->ids.indexOf(entry.track.id);
  if (row >= 0) {
    table->selectionModel()->setCurrentIndex(
        model->index(row, 0),
        QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    table->doItemsLayout();
    table->scrollTo(model->index(row, 0), QAbstractItemView::PositionAtCenter);
  } else
    status->setText("Restored the source filters. This song no longer matches "
                    "them; use Clear filters to browse further.");
}
} // namespace gene
