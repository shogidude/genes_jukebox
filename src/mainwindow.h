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
  bool eventFilter(QObject *, QEvent *) override;
  void closeEvent(QCloseEvent *) override;
  void dragEnterEvent(QDragEnterEvent *) override;
  void dropEvent(QDropEvent *) override;

private:
  Library &db;
  AudioEngine audio;
  Queue queue;
  SourceBoundary boundary;
  QTreeWidget *sidebar, *browseGroups;
  QTableView *table;
  TrackModel *model;
  QLineEdit *search;
  QComboBox *scope, *shuffle, *repeat;
  QCheckBox *splitAlbumsByArtist;
  QListWidget *genres, *artists, *albums;
  QLineEdit *year, *folder;
  QWidget *browser;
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
  QDockWidget *queueDock;
  DropList *queueList;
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
  Query viewQuery() const;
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
  void rebuildPlan(bool play, double pos = 0, bool preserveVisit = true);
  QJsonObject sessionState() const;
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
