// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "library.h"
namespace gene {
Query searchQuery(const QString &);
Query ruleQuery(const QJsonObject &, const Library &, Id owner = 0);
void validateRules(const QJsonObject &, const Library &, Id owner = 0);
QSet<Id> ruleReferences(const QJsonObject &);
QVector<Id> setOperation(const QString &, const QVector<Id> &,
                         const QVector<Id> &);
struct PlaylistMatch {
  Id playlist = 0;
  QVector<int> positions;
  QStringList matched;
};
QVector<PlaylistMatch> findPlaylists(const Library &, const QVector<Id> &tracks,
                                     const QStringList &artists, int atLeast,
                                     const QVector<Id> &exclude = {},
                                     bool guests = false);
} // namespace gene
