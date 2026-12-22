// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "audio.h"
#include "library.h"
#include <QtWidgets>
namespace gene {
class Dialogs {
public:
  static bool scan(QWidget *, Library &, QString initial = {});
  static void details(QWidget *, Library &, const QVector<Id> &,
                      const QString &output);
  static std::optional<QString> name(QWidget *, QString title,
                                     QString initial = {});
  static std::optional<QJsonObject>
  rules(QWidget *, Library &, const QJsonObject &initial = {}, Id owner = 0);
  static void managePlaylists(QWidget *, Library &,
                              std::function<void(const QVector<Id> &)> play,
                              std::function<void(Id)> open);
  static void duplicates(QWidget *, Library &);
  static void history(QWidget *, Library &);
  static void collections(QWidget *, Library &, const QVector<Id> &);
  static void versions(QWidget *, Library &, Id);
  static QVector<Id> orderedPlaylists(QWidget *, Library &,
                                      const QVector<Id> &);
  static QVector<Id> choosePlaylists(QWidget *, Library &,
                                     bool regularOnly = false);
  static bool confirm(QWidget *, QString title, QString text);
  static void message(QWidget *, QString title, QString text);
};
class DropList : public QListWidget {
  Q_OBJECT
public:
  explicit DropList(QWidget *p = nullptr) : QListWidget(p) {
    setAcceptDrops(true);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDefaultDropAction(Qt::MoveAction);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
  }
signals:
  void tracksDropped(QVector<gene::Id>);

protected:
  void dragEnterEvent(QDragEnterEvent *) override;
  void dragMoveEvent(QDragMoveEvent *) override;
  void dropEvent(QDropEvent *) override;
};
} // namespace gene
