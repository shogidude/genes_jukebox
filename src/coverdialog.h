// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "coverlookup.h"
#include <QtWidgets>
namespace gene {
class CoverDialog : public QDialog {
  Q_OBJECT
public:
  CoverDialog(Library &, QVector<Id> selected, QVector<Id> view, bool bulk,
              QWidget *parent = nullptr, CoverHttp::Transport = {});
  CoverLookup &lookup() { return service; }
  void stageLocal(const QString &); // Also used by the file picker.
signals:
  void coversChanged();

private:
  Library &db;
  CoverLookup service;
  QVector<Id> selectedTracks, viewTracks;
  bool bulkMode, updating = false;
  QTreeWidget *rows;
  QHash<Id, QTreeWidgetItem *> rowItems;
  QSet<Id> checkedItems;
  QComboBox *scope, *candidates;
  QLineEdit *album, *artist;
  QLabel *progress, *currentPreview, *candidatePreview, *details;
  QPushButton *startButton, *pauseButton, *applyButton, *downloadButton;
  Id currentId() const;
  void prepare();
  void refresh(Id changedId = 0);
  void preview();
  void guarded(const std::function<void()> &);
  void done(int) override;
};
} // namespace gene
