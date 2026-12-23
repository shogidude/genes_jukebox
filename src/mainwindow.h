// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "boundary.h"
#include "coverlookup.h"
#include "dialogs.h"
#include "trackmodel.h"
#include <QtWidgets>
namespace gene {
class Visualizer;
class CoverDialog;
class CdRipDialog;
class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(Library &, bool testAudio = false,
                      CoverHttp::Transport coverTransport = {});
  ~MainWindow();
  void openOnce(const QString &);
  void scanFolder(const QString &);
  void refresh();
  Library &library() { return db; }
  AudioEngine &engine() { return audio; }
  QTableView *trackTable() const { return table; }
  QLineEdit *searchField() const { return search; }
  void playSelection();
  void showAbout();
  void showCdRipper(QString worker = {}, QStringList arguments = {});

protected:
  bool event(QEvent *) override;
  bool eventFilter(QObject *, QEvent *) override;
  void closeEvent(QCloseEvent *) override;
  void dragEnterEvent(QDragEnterEvent *) override;
  void dropEvent(QDropEvent *) override;

private:
  Library &db;
  AudioEngine audio;
  Queue nowQueue, directQueue;
  bool playingNow = true;
  double directPosition = 0;
  Id directPlaylist = 0;
  QString directName = "Playlist", directVisit;
  QJsonObject directSource;
  Queue &activeQueue() { return playingNow ? nowQueue : directQueue; }
  const Queue &activeQueue() const {
    return playingNow ? nowQueue : directQueue;
  }
  SourceBoundary boundary;
  QTreeWidget *sidebar, *browseGroups;
  QTableView *table;
  TrackModel *model;
  QLineEdit *search;
  QComboBox *scope, *shuffle, *repeat;
  QCheckBox *splitAlbumsByArtist;
  QListWidget *genres, *artists, *albums;
  QLineEdit *year, *folder;
  QWidget *browser, *artistFacet, *albumFacet, *libraryActions, *queueActions;
  QLabel *activeFilters, *playbackSource;
  QPushButton *addAll, *addSelected, *clearFilters, *fullAlbum, *returnSource,
      *resumeQueue, *removeQueue, *clearQueue, *undoQueue, *queueUp, *queueDown;
  QToolButton *undoAddition;
  QLabel *now, *clock, *status, *viewHeading;
  QToolButton *cover, *coverActivity;
  QMenu *coverMenu;
  QAction *automaticCoverAction, *replaceCoverAction, *pauseCoverAction;
  Id displayedCoverTrack = 0;
  CoverHttp::Transport coverTransport;
  std::unique_ptr<CoverLookup> backgroundLookup;
  QPointer<CoverDialog> bulkCoverDialog, singleCoverDialog,
      backgroundCoverDialog;
  QPointer<CdRipDialog> cdRipDialog;
  bool quittingAfterRip = false;
  void updateCover();
  void updateCoverActivity();
  CoverLookup &backgroundCovers();
  void showCoverDialog(bool bulk, const QVector<Id> &tracks);
  void showBackgroundCovers();
  void resetCoverDownloads();
  QSlider *seek, *volume;
  QPushButton *playButton;
  QDockWidget *draftDock;
  QTreeWidget *draft;
  QDialog *mini = nullptr;
  QPointer<Visualizer> visual;
  QTimer tickTimer, filterTimer, facetTimer;
  DspSettings dsp;
  int normalization = 1;
  double fade = 0;
  QVector<QueueEntry> plan;
  QMap<int, QString> visits;
  QMap<int, double> visitSeconds;
  QMap<int, AudioEvent> pendingHistory;
  bool stopBoundary = false, pendingFailedTrack = false;
  QSet<QString> failedOccurrences;
  QString view = "Music", collection;
  QString browseValue;
  QString indexedFolder;
  QHash<QString, QJsonObject> browseStates;
  bool restoringBrowse = false;
  QSet<QString> completedOccurrences;
  QHash<Id, int> queuedCounts;
  bool browseFiltered = false;
  Id playlistId = 0;
  QStringList selectedFacets;
  QVector<Id> beforeSearch;
  int scrollBefore = 0;
  bool searching = false, updating = false, wasPlaying = false;
  double restoredPosition = 0;
  int observedItem = -1;
  QElapsedTimer sleepClock;
  double sleepSeconds = 0;
  QMap<QString, QAction *> actions;
  QThreadPool analysisPool;
  QFutureWatcher<QVector<Track>> analysisWatcher;
  std::atomic_bool analysisCancel{false};
  QVector<Track> pendingAnalysis;
  bool closing = false;
  QHash<QString, double> albumLevels;
  void scheduleAnalysis(QVector<Track> tracks = {});
  void runAnalysis();
  void refreshAnalysisLevels(const QStringList &releases = {});
  void menus();
  void buildUi();
  void refreshSidebar();
  void syncSidebarSelection();
  void refreshBrowseGroups();
  void clearViewFilters();
  Query viewQuery(bool includeGroup = true) const;
  Query filteredQuery(bool includeGroup = true,
                      bool includeFacets = true) const;
  QJsonObject browseState(bool selections = true) const;
  void rememberBrowse();
  void applyBrowse(const QJsonObject &);
  void navigate(QString destination, Id playlist = 0, QString detail = {});
  void restoreBrowseSelection(const QJsonObject &);
  void revealPlaying();
  void returnToSource();
  QStringList playlistRowKeys(Id) const;
  void updateViewControls();
  void updatePlaybackMarkers();
  void filter();
  void facets();
  QVector<Id> selected() const;
  void guarded(const std::function<void()> &);
  QAction *action(QMenu *, QString name, QString shortcut,
                  const std::function<void()> &);
  void selectView(QTreeWidgetItem *);
  void newPlaylist();
  void addToPlaylists(bool add = true);
  void editSmart();
  void startQueue(int index, bool play = true, double position = 0);
  void syncPlaybackPosition();
  void switchSource(bool nowPlaying);
  void addToNowPlaying(bool all, bool immediate = false, bool next = false);
  void addQueueTracks(const QVector<Track> &, const QJsonObject &source,
                      const QStringList &keys, bool immediate = false,
                      bool next = false);
  void editNowPlaying(const QString &operation, int destination = -1,
                      QVector<int> rows = {});
  void resumeNowPlaying();
  void startDirect(const QVector<Id> &, Id playlist = 0, QString name = {},
                   const QVector<Id> &sources = {});
  void persistPlayback();
  void restorePlayback(const QJsonObject &, bool startup = false);
  void rebuildPlan(bool play, double pos = 0, bool preserveVisit = true);
  QJsonObject sessionState();
  void next(bool manual = true);
  void previous();
  void togglePlay();
  void tick();
  void flushEvents(bool force = true);
  void refreshQueue();
  void saveSession();
  void loadSession();
  void bookmarks();
  void timerDialog();
  void addDraft(const QVector<Id> &, bool albums = false);
  void saveDraft();
  void draftMove(int);
  void editPlaylistOrder(int direction);
  void removeFromPlaylist();
  void preferences();
  void equalizer();
  void analyze();
  void backup();
  void restore();
  void showVisualizer(bool ambient);
  void miniPlayer();
  void finder();
  void containing();
  QString viewKey() const;
  void snapshotDraft();
  int sortColumn = -1;
  Qt::SortOrder sortOrder = Qt::AscendingOrder;
  void saveLayout();
  void restoreLayout();
  void applyTheme();
  void updateAudioSettings();
};
} // namespace gene
