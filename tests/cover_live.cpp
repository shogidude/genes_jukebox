// SPDX-License-Identifier: Apache-2.0
#include "coverlookup.h"
#include <QImage>
#include <cstdio>
using namespace gene;
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().size() != 2 || app.arguments()[1] != "--public-example") {
    fprintf(stderr, "Use --public-example to request the public "
                    "MusicBrainz/CAA fixture. No user library is opened.\n");
    return 2;
  }
  QTemporaryDir temporary;
  Library db(QFileInfo(temporary.path()).canonicalFilePath() +
             "/public-example");
  CoverHttp http;
  CoverLookup lookup(db);
  QString id = "76df3287-6cda-33eb-8e9a-044b5e15ffdd";
  QTimer::singleShot(120000, &app, [&] {
    fprintf(stderr, "Public example lookup timed out.\n");
    app.exit(1);
  });
  http.get(
      QUrl("https://musicbrainz.org/ws/2/release/" + id + "?fmt=json"),
      2 * 1024 * 1024, [&](CoverResponse response) {
        auto release = QJsonDocument::fromJson(response.body).object();
        if (response.status != 200 || !response.error.isEmpty() ||
            release["id"].toString() != id) {
          fprintf(stderr, "MusicBrainz public fixture: HTTP %d %s\n",
                  response.status, qPrintable(response.error));
          app.exit(1);
          return;
        }
        try {
          Track t;
          t.path = "/fictional-public-example/track.flac";
          t.album = release["title"].toString();
          for (auto value : release["artist-credit"].toArray()) {
            auto credit = value.toObject();
            t.albumArtist +=
                credit.value("name").toString(
                    credit["artist"].toObject()["name"].toString()) +
                credit["joinphrase"].toString();
          }
          t.artist = t.albumArtist;
          t.year = release["date"].toString().left(4).toInt();
          t.track = 1;
          for (auto media : release["media"].toArray())
            t.trackTotal += media.toObject()["track-count"].toInt();
          auto tracks = db.import({t}, false);
          lookup.replaceJobs(coverAlbums(db, tracks, true), true);
          QObject::connect(&lookup, &CoverLookup::changed, &app, [&](Id) {
            if (lookup.running())
              return;
            auto jobs = lookup.jobIds();
            if (jobs.isEmpty())
              return;
            auto job = lookup.job(jobs[0]);
            if (job["state"] == "Pending")
              return;
            if (job["state"] != "Ready") {
              fprintf(stderr, "Public cover lookup: %s %s\n",
                      qPrintable(job["state"].toString()),
                      qPrintable(job["error"].toString()));
              app.exit(1);
              return;
            }
            auto data = db.sql("SELECT image FROM cover_jobs WHERE id=?",
                               {jobs[0]})[0][0]
                            .toByteArray();
            QImage image;
            image.loadFromData(data);
            auto report =
                QJsonDocument(
                    QJsonObject{
                        {"publicFixture", id},
                        {"searchAndCandidateDownload", "passed"},
                        {"chosenRelease", job["loaded"].toObject()["id"]},
                        {"verifiedTLS", true},
                        {"width", image.width()},
                        {"height", image.height()},
                        {"cachedBytes", data.size()},
                        {"sslBackend", QSslSocket::activeBackend()},
                        {"tlsRuntime", QSslSocket::sslLibraryVersionString()}})
                    .toJson();
            fwrite(report.constData(), 1, report.size(), stdout);
            app.exit(0);
          });
          lookup.start();
        } catch (const std::exception &e) {
          fprintf(stderr, "%s\n", e.what());
          app.exit(1);
        }
      });
  return app.exec();
}
