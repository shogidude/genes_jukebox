// SPDX-License-Identifier: Apache-2.0
#include "coverlookup.h"
#include "safe_file.h"
#include <QImageReader>
#include <QPainter>
namespace gene {
namespace {
QString json(const QJsonObject &o) {
  return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
QString quoted(QString s) {
  // Lucene quoted strings: only these two characters need escaping.
  s = s.left(256);
  s.replace("\\", "\\\\");
  s.replace("\"", "\\\"");
  return "\"" + s + "\"";
}
QString credit(const QJsonArray &a) {
  QString s;
  for (auto v : a) {
    auto o = v.toObject();
    s += o.value("name").toString(
        o.value("artist").toObject().value("name").toString());
    s += o.value("joinphrase").toString();
  }
  return s.trimmed().left(256);
}
QJsonObject parse(const QByteArray &b) {
  QJsonParseError error;
  auto d = QJsonDocument::fromJson(b, &error);
  if (error.error != QJsonParseError::NoError || !d.isObject())
    throw Error("The service returned invalid JSON.");
  return d.object();
}
} // namespace
CoverHttp::CoverHttp(QObject *p, Transport t)
    : QObject(p), transport(std::move(t)) {}
CoverHttp::~CoverHttp() { cancel(); }
bool CoverHttp::allowed(const QUrl &u) {
  auto h = u.host().toLower();
  return u.isValid() && u.scheme() == "https" && u.userInfo().isEmpty() &&
         (u.port() == -1 || u.port() == 443) &&
         (h == "musicbrainz.org" || h == "coverartarchive.org" ||
          h == "archive.org" || h.endsWith(".archive.org"));
}
void CoverHttp::cancel() {
  ++generation;
  if (reply) {
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
    reply = nullptr;
  }
}
void CoverHttp::get(const QUrl &u, qsizetype limit, Done done) {
  cancel();
  attempt(u, limit, std::move(done), generation, 0, 0);
}
void CoverHttp::attempt(QUrl u, qsizetype limit, Done done, quint64 token,
                        int tries, int redirects, int delay) {
  if (!allowed(u)) {
    done({0, {}, "Blocked an unexpected or insecure artwork URL."});
    return;
  }
  // Shared across dialogs, including redirects and retries. One stream, <=1/s.
  static qint64 nextRequest = 0;
  static QElapsedTimer throttleClock;
  if (!throttleClock.isValid())
    throttleClock.start();
  auto now = throttleClock.elapsed();
  auto when = qMax(nextRequest, now + delay);

  QTimer::singleShot(
      int(qMin<qint64>(when - now, INT_MAX)), Qt::PreciseTimer, this,
      [=, this] {
        if (token != generation)
          return;
        if (throttleClock.elapsed() < nextRequest) {
          attempt(u, limit, done, token, tries, redirects);
          return;
        }
        nextRequest = throttleClock.elapsed() + 1100;
        QPointer<CoverHttp> self(this);
        auto completed = [=, this](CoverResponse r) {
          if (!self || token != generation)
            return;
          // Leave a full interval after the response as well as dispatch;
          // variable DNS/TLS latency must not bunch requests at the server.
          nextRequest = qMax(nextRequest, throttleClock.elapsed() + 1100);
          if (r.body.size() > limit) {
            done({0, {}, "Artwork response exceeded the size limit."});
            return;
          }
          if (!r.redirect.isEmpty()) {
            if (redirects >= 5) {
              done({0, {}, "Too many artwork redirects."});
              return;
            }
            auto destination = u.resolved(r.redirect);
            // Older CAA records contain HTTP archive URLs; upgrade before
            // connecting.
            if (destination.scheme() == "http")
              destination.setScheme("https");
            attempt(destination, limit, done, token, tries, redirects + 1);
            return;
          }
          if ((r.status == 429 || r.status == 503 || r.status == 502 ||
               r.status == 504 ||
               (r.status == 0 && r.error == "Network request failed.")) &&
              tries < 3 && r.retryMs <= 3600000) {
            attempt(u, limit, done, token, tries + 1, redirects,
                    qMax(r.retryMs, 2000 << tries));
            return;
          }
          done(r);
        };
        if (transport) {
          transport(u, limit, completed);
          return;
        }
        if (!manager) {
          manager = std::make_unique<QNetworkAccessManager>();
          manager->setProxy(QNetworkProxy::NoProxy);
          manager->setCache(nullptr);
        }
        QNetworkRequest request(u);
        request.setHeader(
            QNetworkRequest::UserAgentHeader,
            "GenesJukebox/" GENE_APP_VERSION
            " (https://github.com/shogidude/genes_jukebox)");
        request.setRawHeader("Accept",
                             "application/json, image/jpeg, image/png");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,
                             QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,
                             QNetworkRequest::Manual);
        request.setTransferTimeout(20000);
        auto *r = manager->get(request);
        reply = r;
        r->setReadBufferSize(limit + 1);
        QTimer::singleShot(20000, r, [r] {
          if (!r->isFinished())
            r->abort();
        });
        auto bytes = std::make_shared<QByteArray>();
        auto oversized = std::make_shared<bool>(false);
        connect(r, &QIODevice::readyRead, this, [r, bytes, oversized, limit] {
          *bytes += r->readAll();
          if (bytes->size() > limit) {
            *oversized = true;
            bytes->clear();
            r->abort();
          }
        });
        connect(
            r, &QNetworkReply::metaDataChanged, this, [r, oversized, limit] {
              if (r->header(QNetworkRequest::ContentLengthHeader).toLongLong() >
                  limit) {
                *oversized = true;
                r->abort();
              }
            });
        connect(r, &QNetworkReply::finished, this, [=, this] {
          CoverResponse result;
          result.status =
              r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
          result.redirect =
              r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
          result.body = *bytes + r->readAll();
          auto retry = r->rawHeader("Retry-After");
          bool ok = false;
          qint64 seconds = retry.toLongLong(&ok);
          if (!ok && !retry.isEmpty())
            seconds =
                QDateTime::currentDateTimeUtc().secsTo(QDateTime::fromString(
                    QString::fromLatin1(retry), Qt::RFC2822Date));
          result.retryMs =
              int(qBound(qint64(0), seconds, qint64(INT_MAX / 1000)) * 1000);
          if (*oversized)
            result.error = "Artwork response exceeded the size limit.";
          else if (r->error() == QNetworkReply::SslHandshakeFailedError)
            result.error = "TLS verification failed; no cover was downloaded.";
          else if (r->error() != QNetworkReply::NoError &&
                   (result.status == 0 ||
                    (result.status >= 200 && result.status < 300))) {
            // A successful status line does not make a truncated transfer
            // complete.
            result.status = 0;
            result.error = "Network request failed.";
          }
          r->deleteLater();
          reply = nullptr;
          completed(result);
        });
      });
}
QByteArray prepareCover(const QByteArray &bytes) {
  if (bytes.isEmpty() || bytes.size() > 8 * 1024 * 1024)
    throw Error("Choose an image smaller than 8 MB.");
  QBuffer buffer;
  buffer.setData(bytes);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  reader.setAutoTransform(true);
  auto format = reader.format().toLower();
  auto size = reader.size();
  if ((format != "png" && format != "jpeg" && format != "jpg" &&
       format != "bmp") ||
      !size.isValid() || size.width() > 12000 || size.height() > 12000 ||
      qint64(size.width()) * size.height() > 40000000)
    throw Error(
        "Use a valid PNG, JPEG, or BMP image of at most 40 megapixels.");
  if (size.width() > 1200 || size.height() > 1200)
    reader.setScaledSize(size.scaled(1200, 1200, Qt::KeepAspectRatio));
  auto image = reader.read();
  if (image.isNull())
    throw Error("The cover image could not be decoded.");
  if (image.width() > 1200 || image.height() > 1200)
    image =
        image.scaled(1200, 1200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  QImage clean(image.size(), QImage::Format_RGB32);
  clean.fill(Qt::white);
  {
    QPainter p(&clean);
    p.drawImage(0, 0, image);
  }
  QByteArray out;
  QBuffer target(&out);
  target.open(QIODevice::WriteOnly);
  if (!clean.save(&target, "JPEG", 92) || out.size() > 8 * 1024 * 1024)
    throw Error("Could not store the cover image.");
  return out;
}
QByteArray readLocalCover(const QString &path) {
  SafeFile file(path);
  auto identity = file.identity();
  auto size = identity.size;
  if (size > 8 * 1024 * 1024)
    throw Error("Choose an image smaller than 8 MB.");
  QByteArray bytes;
  bytes.resize(size);
  qint64 read = 0;
  while (read < bytes.size()) {
    auto n = file.read(bytes.data() + read, bytes.size() - read);
    if (n <= 0)
      throw Error("Cannot read the selected image.");
    read += n;
  }
  if (file.identity() != identity)
    throw Error("The selected image changed. Choose it again.");
  return bytes;
}
QVector<QJsonObject> coverAlbums(Library &db, const QVector<Id> &scope,
                                 bool missingOnly) {
  QSet<Id> selected(scope.begin(), scope.end());
  QMap<QString, QVector<Track>> groups;
  Query query;
  if (scope.size() == 1) {
    auto t = db.track(scope[0]);
    query.where +=
        " AND gene_fold(coalesce(json_extract(data,'$.album'),''))=?"
        " AND gene_fold(coalesce(json_extract(data,'$.albumArtist'),''))=?"
        " AND gene_fold(coalesce(json_extract(data,'$.edition'),''))=?"
        " AND coalesce(json_extract(data,'$.year'),0)=?";
    query.parameters = {fold(t.album), fold(t.albumArtist), fold(t.edition),
                        t.year};
  }
  // Folder is only an internal grouping boundary. It is never a search term.
  for (auto id : db.select(query)) {
    auto t = db.track(id);
    auto folder = QFileInfo(t.path).absolutePath();
    if (t.disc > 0 &&
        QRegularExpression("^(disc|disk|cd)[ _-]*[0-9]+$",
                           QRegularExpression::CaseInsensitiveOption)
            .match(QFileInfo(folder).fileName())
            .hasMatch())
      folder = QFileInfo(folder).absolutePath();
    QJsonArray key{folder, fold(t.album), fold(t.albumArtist), fold(t.edition),
                   t.year};
    groups[QString::fromUtf8(QJsonDocument(key).toJson(QJsonDocument::Compact))]
        << t;
  }
  QVector<QJsonObject> albums;
  for (const auto &tracks : groups) {
    bool included = false, missing = false;
    QSet<QString> artists;
    QVector<Id> ids;
    QSet<QString> positions;
    QMap<int, int> totals;
    QSet<int> discs;
    int discTotal = 0;
    bool countsConsistent = true;
    for (const auto &t : tracks) {
      included |= selected.contains(t.id);
      missing |= !db.hasCover(t.id);
      artists.insert(t.artist);
      int disc = qMax(1, t.disc);
      discs.insert(disc);
      discTotal = qMax(discTotal, t.discTotal);
      if (t.trackTotal > 0) {
        if (totals.contains(disc) && totals[disc] != t.trackTotal)
          countsConsistent = false;
        totals[disc] = t.trackTotal;
      }
      ids << t.id;
      if (t.track > 0)
        positions.insert(QString::number(t.disc) + ":" +
                         QString::number(t.track));
    }
    if (!included || (missingOnly && !missing))
      continue;
    const auto &t = tracks[0];
    auto artist = t.albumArtist.isEmpty()
                      ? (artists.size() == 1 ? t.artist : "Various Artists")
                      : t.albumArtist;
    int expectedCount =
        positions.size() == tracks.size() ? int(positions.size()) : 0;
    if (countsConsistent && totals.size() == discs.size()) {
      qint64 totalCount = 0;
      for (auto total : totals)
        totalCount += total;
      expectedCount = totalCount <= 100000 ? int(totalCount) : 0;
    }
    if (!countsConsistent || discs.size() < discTotal)
      expectedCount = 0;
    albums << QJsonObject{
        {"album", t.album},
        {"artist", artist},
        {"mixed", t.albumArtist.isEmpty() && artists.size() > 1},
        {"edition", t.edition},
        {"year", t.year},
        {"trackCount", expectedCount},
        {"tracks", idsJson(ids)}};
  }
  std::stable_sort(albums.begin(), albums.end(), [](const auto &a, const auto &b) {
    return std::pair{alphabeticalKey(a["album"].toString()),
                     alphabeticalKey(a["artist"].toString())} <
           std::pair{alphabeticalKey(b["album"].toString()),
                     alphabeticalKey(b["artist"].toString())};
  });
  return albums;
}
QJsonArray coverCandidates(const QJsonObject &album,
                           const QJsonObject &response) {
  QVector<QJsonObject> results;
  QSet<QString> seen;
  static const QRegularExpression uuid(
      "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]"
      "{12}$");
  for (auto value : response["releases"].toArray()) {
    auto r = value.toObject();
    auto id = r["id"].toString();
    if (!uuid.match(id).hasMatch() || seen.contains(id))
      continue;
    seen.insert(id);
    auto artist = credit(r["artist-credit"].toArray());
    auto edition = r["disambiguation"].toString().left(256);
    int count = r["track-count"].toInt();
    if (!count) {
      qint64 totalCount = 0;
      for (auto m : r["media"].toArray())
        totalCount += qMax(0, m.toObject()["track-count"].toInt());
      count = totalCount <= 100000 ? int(totalCount) : 0;
    }
    if (count < 0 || count > 100000)
      count = 0;
    auto title = r["title"].toString().left(256);
    auto date = r["date"].toString().left(32);
    bool exact =
        !album["mixed"].toBool() && !album["artist"].toString().isEmpty() &&
        fold(title) == fold(album["album"].toString()) &&
        fold(artist) == fold(album["artist"].toString()) &&
        fold(edition) == fold(album["edition"].toString()) &&
        album["year"].toInt() > 0 &&
        date.left(4).toInt() == album["year"].toInt() &&
        album["trackCount"].toInt() > 0 && count == album["trackCount"].toInt();
    auto score = (fold(title) == fold(album["album"].toString()) ? 4 : 0) +
                 (fold(artist) == fold(album["artist"].toString()) ? 4 : 0) +
                 (date.left(4).toInt() == album["year"].toInt() ? 1 : 0) +
                 (count == album["trackCount"].toInt() ? 1 : 0) +
                 (exact ? 10 : 0);
    results << QJsonObject{
        {"id", id},
        {"title", title},
        {"artist", artist},
        {"edition", edition},
        {"date", date},
        {"country", r["country"]},
        {"tracks", count},
        {"exact", exact},
        {"score", score},
        {"source", QString("https://musicbrainz.org/release/") + id},
        {"provider", "MusicBrainz / Cover Art Archive"}};
  }
  std::sort(results.begin(), results.end(), [](auto a, auto b) {
    return a["score"].toInt() > b["score"].toInt();
  });
  int exact = 0;
  for (auto v : results)
    if (v["exact"].toBool())
      ++exact;
  QJsonArray limited;
  for (auto v : results) {
    auto c = v;
    c["confident"] = exact == 1 &&
                     response["count"].toInt(results.size()) <= 25 &&
                     c["exact"].toBool();
    limited << c;
    if (limited.size() == 8)
      break;
  }
  return limited;
}
CoverLookup::CoverLookup(Library &d, QObject *p, CoverHttp::Transport t,
                         int queueSlot)
    : QObject(p), db(d), http(this, std::move(t)), slot(queueSlot) {
  db.sql("UPDATE cover_jobs SET state='Pending' WHERE state IN "
         "('Searching','Downloading') AND slot=?",
         {slot});
}
CoverLookup::~CoverLookup() { http.cancel(); }
QVector<Id> CoverLookup::jobIds() const {
  QVector<Id> ids;
  for (auto r :
       db.sql("SELECT id FROM cover_jobs WHERE slot=? ORDER BY id", {slot}))
    ids << r[0].toLongLong();
  return ids;
}
QJsonObject CoverLookup::job(Id id) const {
  auto r = db.sql("SELECT data,state,checked FROM cover_jobs WHERE id=?", {id});
  if (r.isEmpty())
    return {};
  auto o = parse(r[0][0].toByteArray());
  o["state"] = r[0][1].toString();
  o["checked"] = r[0][2].toBool();
  return o;
}
void CoverLookup::save(Id id, const QJsonObject &o, const QString &state,
                       bool checked, const QByteArray &image) {
  auto data = o;
  data.remove("state");
  data.remove("checked");
  db.sql("UPDATE cover_jobs SET data=?,state=?,checked=?,image=? WHERE id=?",
         {json(data), state, checked, image, id});
  emit changed(id);
}
void CoverLookup::replaceJobs(const QVector<QJsonObject> &albums,
                              bool missing) {
  pause();
  db.transaction([&] {
    db.sql("DELETE FROM cover_jobs WHERE slot=?", {slot});
    for (auto a : albums) {
      a["onlyMissing"] = missing;
      db.sql("INSERT INTO cover_jobs(data,slot) VALUES(?,?)", {json(a), slot});
    }
  });
  message = QString("%1 albums queued. Start sends album and artist metadata "
                    "to MusicBrainz.")
                .arg(albums.size());
  emit changed();
}
void CoverLookup::enqueueAutomatic(const QVector<QJsonObject> &albums) {
  if (albums.isEmpty())
    return;
  // A separate persistent queue leaves bulk searches and replacements intact.
  // Repeated clicks on an album reuse its pending or downloaded result.
  for (auto album : albums) {
    auto tracks = jsonIds(album["tracks"].toArray());
    std::sort(tracks.begin(), tracks.end());
    Id existing = 0;
    for (auto id : jobIds()) {
      auto other = jsonIds(job(id)["tracks"].toArray());
      std::sort(other.begin(), other.end());
      if (tracks == other) {
        existing = id;
        break;
      }
    }
    if (existing) {
      auto old = job(existing);
      auto state = old["state"].toString();
      if (state == "Pending" || state == "Searching" ||
          state == "Downloading" || state == "Ready")
        continue;
    }
    album["onlyMissing"] = true;
    album["autoApply"] = true;
    if (existing)
      save(existing, album, "Pending");
    else
      db.sql("INSERT INTO cover_jobs(data,slot) VALUES(?,?)",
             {json(album), slot});
  }
  emit changed();
  start();
}
void CoverLookup::start() {
  if (active)
    return;
  active = true;
  message =
      "Looking up covers… requests are spaced at least 1.1 seconds apart.";
  emit changed();
  next();
}
void CoverLookup::pause() {
  active = false;
  http.cancel();
  if (current)
    db.sql("UPDATE cover_jobs SET state='Pending' WHERE id=? AND state IN "
           "('Searching','Downloading')",
           {current});
  current = 0;
  message = "Paused — results saved. Resume explicitly to continue.";
  emit changed();
}
void CoverLookup::cancel() {
  pause();
  message =
      "Cancelled — completed results kept; Resume can continue pending albums.";
  emit changed();
}
QString CoverLookup::progress() const {
  auto rows = db.sql(
      "SELECT state,count(*) FROM cover_jobs WHERE slot=? GROUP BY state",
      {slot});
  QStringList counts;
  for (auto r : rows)
    counts << QString("%1 %2").arg(r[1].toInt()).arg(r[0].toString().toLower());
  return message + "\n" + counts.join(" · ");
}
void CoverLookup::next() {
  if (!active)
    return;
  auto rows = db.sql("SELECT id FROM cover_jobs WHERE state='Pending' AND "
                     "slot=? ORDER BY id LIMIT 1",
                     {slot});
  if (rows.isEmpty()) {
    active = false;
    current = 0;
    message =
        slot == 2
            ? "Background lookup finished. Clear matches were saved; "
              "review any other candidates."
            : "Lookup finished. Review the candidates, then Apply Selected.";
    emit changed();
    return;
  }
  current = rows[0][0].toLongLong();
  auto o = job(current);
  if (o["onlyMissing"].toBool()) {
    bool missing = false;
    for (auto id : jsonIds(o["tracks"].toArray()))
      missing |= !db.track(id).removed && !db.hasCover(id);
    if (!missing) {
      save(current, o, "Skipped");
      QTimer::singleShot(0, this, &CoverLookup::next);
      return;
    }
  }
  if (!o["candidates"].toArray().isEmpty())
    fetch(current);
  else
    search(current);
}
void CoverLookup::fail(Id id, const QString &error, bool stopQueue) {
  auto o = job(id);
  o["error"] = error;
  save(id, o, "Error");
  if (stopQueue) {
    active = false;
    current = 0;
    http.cancel();
    message = "Lookup paused: " + error +
              " Retry Unmatched later; pending albums are saved.";
    emit changed();
  } else
    QTimer::singleShot(0, this, &CoverLookup::next);
}
void CoverLookup::search(Id id) {
  auto o = job(id);
  auto title = o.value("queryAlbum").toString(o["album"].toString());
  auto artist = o.value("queryArtist").toString(o["artist"].toString());
  if (title.trimmed().isEmpty()) {
    fail(id, "Add an album title, then Search again.");
    return;
  }
  QUrl url("https://musicbrainz.org/ws/2/release/");
  QUrlQuery query;
  QString term = "release:" + quoted(title);
  if (!artist.trimmed().isEmpty())
    term += " AND artist:" + quoted(artist);
  query.addQueryItem("query", term);
  query.addQueryItem("fmt", "json");
  query.addQueryItem("limit", "25");
  url.setQuery(query);
  save(id, o, "Searching");
  http.get(url, 2 * 1024 * 1024, [this, id](CoverResponse r) {
    if (!r.error.isEmpty() || r.status != 200) {
      fail(id,
           r.error.isEmpty()
               ? QString("MusicBrainz returned HTTP %1. Retry later.")
                     .arg(r.status)
               : r.error,
           r.status == 0 || r.status == 429 || r.status >= 500);
      return;
    }
    try {
      auto o = job(id);
      auto response = parse(r.body);
      if (!response["releases"].isArray())
        throw Error("MusicBrainz returned an invalid release list.");
      o["candidates"] = coverCandidates(o, response);
      o["choice"] = 0;
      o.remove("error");
      if (o["candidates"].toArray().isEmpty()) {
        save(id, o, "No match");
        next();
      } else {
        save(id, o, "Downloading");
        fetch(id);
      }
    } catch (const std::exception &e) {
      fail(id, e.what(), true);
    }
  });
}
void CoverLookup::fetch(Id id) {
  auto o = job(id);
  auto candidates = o["candidates"].toArray();
  int index = o["choice"].toInt();
  if (index < 0 || index >= candidates.size()) {
    save(id, o, "No match");
    next();
    return;
  }
  auto c = candidates[index].toObject();
  save(id, o, "Downloading");
  QUrl url("https://coverartarchive.org/release/" + c["id"].toString() +
           "/front-1200");
  http.get(url, 8 * 1024 * 1024, [this, id, index, url](CoverResponse r) {
    auto o = job(id);
    if (r.status == 404) {
      auto cs = o["candidates"].toArray();
      auto c = cs[index].toObject();
      c["unavailable"] = true;
      cs[index] = c;
      o["candidates"] = cs;
      if (o["manualChoice"].toBool()) {
        o["error"] = "This release has no front cover. Choose another "
                     "candidate or a local image.";
        save(id, o, "No match");
        next();
      } else {
        o["choice"] = index + 1;
        save(id, o, "Downloading");
        fetch(id);
      }
      return;
    }
    if (!r.error.isEmpty() || r.status != 200) {
      fail(id,
           r.error.isEmpty()
               ? QString("Cover Art Archive returned HTTP %1. Retry later.")
                     .arg(r.status)
               : r.error,
           r.status == 0 || r.status == 429 || r.status >= 500);
      return;
    }
    try {
      auto image = prepareCover(r.body);
      auto c = o["candidates"].toArray()[index].toObject();
      QImage pixels;
      pixels.loadFromData(image);
      c["width"] = pixels.width();
      c["height"] = pixels.height();
      c["imageUrl"] = url.toString();
      o["loaded"] = c;
      o.remove("error");
      bool confident = c["confident"].toBool() && !o["manualChoice"].toBool();
      if (o["autoApply"].toBool() && confident) {
        int changed =
            db.changeCovers({{jsonIds(o["tracks"].toArray()), image, c, true}});
        save(id, o, changed ? "Applied" : "Skipped");
        if (changed)
          emit coversChanged();
      } else
        save(id, o, "Ready", confident, image);
      next();
    } catch (const std::exception &e) {
      fail(id, e.what());
    }
  });
}
void CoverLookup::check(Id id, bool value) {
  db.sql("UPDATE cover_jobs SET checked=? WHERE id=? AND state='Ready'",
         {value, id});
  emit changed(id);
}
void CoverLookup::choose(Id id, int candidate) {
  pause();
  auto o = job(id);
  if (candidate < 0 || candidate >= o["candidates"].toArray().size())
    return;
  o["choice"] = candidate;
  o["manualChoice"] = true;
  o.remove("loaded");
  save(id, o, "Pending");
  start();
}
void CoverLookup::retry(Id id, const QString &album, const QString &artist) {
  pause();
  auto o = job(id);
  o["queryAlbum"] = album.left(256);
  o["queryArtist"] = artist.left(256);
  o.remove("candidates");
  o.remove("loaded");
  o.remove("error");
  o.remove("manualChoice");
  save(id, o, "Pending");
  start();
}
void CoverLookup::retryUnmatched() {
  pause();
  for (auto id : jobIds()) {
    auto o = job(id);
    if (o["state"] == "Error" || o["state"] == "No match") {
      o.remove("candidates");
      o.remove("error");
      save(id, o, "Pending");
    }
  }
  start();
}
void CoverLookup::local(Id id, const QByteArray &bytes) {
  pause();
  auto image = prepareCover(bytes);
  auto o = job(id);
  QImage p;
  p.loadFromData(image);
  o["loaded"] = QJsonObject{{"provider", "Local image"},
                            {"width", p.width()},
                            {"height", p.height()}};
  o.remove("error");
  save(id, o, "Ready", true, image);
}
int CoverLookup::applyChecked() {
  pause();
  QVector<CoverChange> changes;
  QVector<Id> applied;
  for (auto r : db.sql("SELECT id,data,image FROM cover_jobs WHERE "
                       "state='Ready' AND checked=1 AND slot=?",
                       {slot})) {
    auto o = parse(r[1].toByteArray());
    if (r[2].toByteArray().isEmpty())
      continue;
    changes << CoverChange{jsonIds(o["tracks"].toArray()), r[2].toByteArray(),
                           o["loaded"].toObject(), o["onlyMissing"].toBool()};
    applied << r[0].toLongLong();
  }
  int count = db.changeCovers(changes);
  db.transaction([&] {
    for (auto id : applied)
      db.sql("UPDATE cover_jobs SET state='Applied',checked=0,image=NULL WHERE "
             "id=?",
             {id});
  });
  message = QString("Applied covers to %1 tracks. Edit → Undo restores the "
                    "previous choices.")
                .arg(count);
  emit changed();
  if (count)
    emit coversChanged();
  return count;
}
} // namespace gene
