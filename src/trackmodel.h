// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "library.h"
#include <QAbstractTableModel>
namespace gene {
class TrackModel : public QAbstractTableModel {
  Q_OBJECT
public:
  explicit TrackModel(Library &, QObject *parent = nullptr);
  int rowCount(const QModelIndex &parent = {}) const override;
  int columnCount(const QModelIndex &parent = {}) const override;
  QVariant data(const QModelIndex &, int role = Qt::DisplayRole) const override;
  QVariant headerData(int, Qt::Orientation, int role) const override;
  Qt::ItemFlags flags(const QModelIndex &) const override;
  QStringList mimeTypes() const override;
  QMimeData *mimeData(const QModelIndexList &) const override;
  Qt::DropActions supportedDragActions() const override {
    return Qt::CopyAction | Qt::MoveAction;
  }
  void setIds(const QVector<Id> &);
  void invalidate(Id);
  void sort(int, Qt::SortOrder) override;
  Track at(int) const;
  QVector<Id> ids;
  bool artView = false;
  static QStringList columns();
signals:
  void orderChanged();

private:
  Library &db;
  mutable QCache<Id, Track> cache{512};
};
} // namespace gene
