// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "library.h"
#include <QtNetwork>
namespace gene {
// The injectable transport is used only by deterministic tests; production uses
// Qt's verified TLS transport with a fixed provider allowlist.
struct CoverResponse {
  int status = 0;
  QByteArray body;
  QString error;
  int retryMs = 0;
  QUrl redirect;
};
class CoverHttp : public QObject {
public:
  using Done = std::function<void(CoverResponse)>;
  using Transport = std::function<void(QUrl, qsizetype, Done)>;
  explicit CoverHttp(QObject *parent = nullptr, Transport transport = {});
  ~CoverHttp();
  void get(const QUrl &, qsizetype limit, Done);
  void cancel();
  static bool allowed(const QUrl &);

private:
  Transport transport;
  std::unique_ptr<QNetworkAccessManager> manager;
  QPointer<QNetworkReply> reply;
  quint64 generation = 0;
  void attempt(QUrl, qsizetype, Done, quint64, int tries, int redirects,
               int delay = 0);
};
QByteArray prepareCover(const QByteArray &);
QByteArray readLocalCover(const QString &);
QVector<QJsonObject> coverAlbums(Library &, const QVector<Id> &scope,
                                 bool missingOnly);
QJsonArray coverCandidates(const QJsonObject &album,
                           const QJsonObject &response);
class CoverLookup : public QObject {
  Q_OBJECT
public:
  explicit CoverLookup(Library &, QObject *parent = nullptr,
                       CoverHttp::Transport = {}, int queueSlot = 0);
  ~CoverLookup();
  void replaceJobs(const QVector<QJsonObject> &albums, bool missingOnly);
  void enqueueAutomatic(const QVector<QJsonObject> &albums);
  void start();
  void pause();
  void cancel();
  bool running() const { return active; }
  QString progress() const;
  QJsonObject job(Id) const;
  void check(Id, bool);
  void choose(Id, int candidate);
  void retry(Id, const QString &album, const QString &artist);
  void retryUnmatched();
  void local(Id, const QByteArray &);
  int applyChecked();
  QVector<Id> jobIds() const;
signals:
  void changed(gene::Id changedId = 0);
  void coversChanged();

private:
  Library &db;
  CoverHttp http;
  bool active = false;
  QString message = "Ready — no network requests until Start or Search.";
  Id current = 0;
  int slot = 0;
  void next();
  void search(Id);
  void fetch(Id);
  void save(Id, const QJsonObject &, const QString &state, bool checked = false,
            const QByteArray &image = {});
  void fail(Id, const QString &, bool stopQueue = false);
};
} // namespace gene
