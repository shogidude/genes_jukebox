// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
namespace gene {
static const QSet<QString> textFields = {
    "title", "artist", "albumArtist", "album", "genre",   "edition",   "format",
    "codec", "path",   "tags",        "notes", "credits", "releaseKey"};
static const QSet<QString> numberFields = {
    "year",  "originalYear", "rating",     "favorite", "duration", "plays",
    "skips", "added",        "lastPlayed", "listened", "position", "track",
    "disc",  "rate",         "bits",       "bitrate"};
static QString fieldExpr(QString field, bool sorting = false) {
  if (field == "folder" || field == "filename")
    field = "path";
  if (field == "dateAdded")
    field = "added";
  if (field == "playCount")
    field = "plays";
  if (field == "skipCount")
    field = "skips";
  if (field == "lastPlay")
    field = "lastPlayed";
  if (!textFields.contains(field) && !numberFields.contains(field))
    throw Error("Unknown rule field: " + field);
  return textFields.contains(field)
             ? (sorting ? "gene_sort(json_extract(data,'$."
                        : "gene_fold(json_extract(data,'$.") + field + "'))"
             : "coalesce(json_extract(data,'$." + field + "'),0)";
}
Query searchQuery(const QString &s) {
  if (s.size() > 4096)
    throw Error("Search is limited to 4096 characters.");
  Query q;
  QRegularExpression re(R"re((-?)(?:(\w+):)?("[^"]*"|\S+))re");
  auto it = re.globalMatch(s);
  int count = 0;
  while (it.hasNext()) {
    if (++count > 64)
      throw Error("Too many search terms.");
    auto m = it.next();
    bool exclude = m.captured(1) == "-";
    QString field = m.captured(2), term = m.captured(3);
    bool phrase = term.startsWith('"');
    if (phrase)
      term = term.mid(1, term.size() - 2);
    if (term.isEmpty())
      continue;
    QString condition;
    if (field == "year" || field == "rating" || field == "plays") {
      auto expr = fieldExpr(field);
      auto range = term.split('-');
      bool ok = false;
      int low = range[0].toInt(&ok);
      if (!ok)
        throw Error("Expected numeric search value.");
      int high = low;
      if (range.size() == 2) {
        high = range[1].toInt(&ok);
        if (!ok)
          throw Error("Expected numeric range.");
      }
      condition = expr + " BETWEEN ? AND ?";
      q.parameters << low << high;
    } else if (field == "folder" || field == "path" || field == "filename") {
      condition = fieldExpr(field) + " LIKE ? ESCAPE '\\'";
      term = fold(term);
      term.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
      q.parameters << "%" + term + "%";
    } else {
      QString col;
      if (!field.isEmpty()) {
        if (!textFields.contains(field))
          throw Error("Unknown search field: " + field);
        col = field + ":";
      }
      term = fold(term);
      term.replace('"', "\"\"");
      QString match = col + "\"" + term + "\"" + (phrase ? "" : "*");
      condition = "id IN (SELECT rowid FROM track_fts WHERE track_fts MATCH ?)";
      q.parameters << match;
    }
    q.where += " AND " + QString(exclude ? "NOT (" : "(") + condition + ")";
  }
  return q;
}
struct Compiler {
  const Library &db;
  QVariantList args;
  QVector<Id> stack;
  int leaves = 0;
  QString node(const QJsonObject &o, int depth = 0) {
    if (depth > 8 || ++leaves > 256)
      throw Error("Rules exceed 8 levels or 256 nodes.");
    if (o.contains("all") || o.contains("any")) {
      QString type = o.contains("all") ? "all" : "any";
      auto children = o[type].toArray();
      QStringList parts;
      for (auto v : children) {
        if (!v.isObject())
          throw Error("Each rule must be an object.");
        parts << node(v.toObject(), depth + 1);
      }
      return parts.isEmpty()
                 ? (type == "all" ? "1" : "0")
                 : "(" + parts.join(type == "all" ? " AND " : " OR ") + ")";
    }
    if (o.contains("search")) {
      auto q = searchQuery(o["search"].toString());
      args += q.parameters;
      return "(" + q.where + ")";
    }
    QString field = o["field"].toString(), op = o["op"].toString();
    auto v = o["value"];
    if (field == "playlist") {
      Id id = v.toInteger();
      if (stack.contains(id)) {
        QStringList loop;
        for (auto i : stack)
          loop << QString::number(i);
        loop << QString::number(id);
        throw Error("Circular playlist reference: " + loop.join(" → "));
      }
      auto p = db.playlist(id);
      QString sub;
      if (p.smart) {
        stack << id;
        sub = node(p.rules.value("rules").toObject().isEmpty()
                       ? p.rules
                       : p.rules["rules"].toObject(),
                   depth + 1);
        stack.removeLast();
      } else {
        args << id;
        sub = "id IN (SELECT track_id FROM occurrences WHERE playlist_id=?)";
      }
      if (op == "excludes")
        sub = "NOT (" + sub + ")";
      else if (op != "contains" && op != "exact")
        throw Error("Membership supports contains or excludes.");
      return sub;
    }
    if (field == "neverPlayed")
      return "coalesce(json_extract(data,'$.plays'),0)=0";
    QString expr = fieldExpr(field);
    bool text =
        textFields.contains(field) || field == "folder" || field == "filename";
    if (op == "empty")
      return text ? "(" + expr + " IS NULL OR " + expr + "='')"
                  : "(" + expr + "=0)";
    if (op == "never")
      return "(" + expr + "=0)";
    if (op == "within" || op == "older") {
      double days = v.toDouble(-1);
      if (days < 0 || days > 365000)
        throw Error("Date rules require a nonnegative number of days.");
      args << QDateTime::currentSecsSinceEpoch() - qint64(days * 86400);
      return "(" + expr + (op == "within" ? ">= ?" : "< ?") + " AND " + expr +
             ">0)";
    }
    if (op == "range") {
      auto a = v.toArray();
      if (a.size() != 2)
        throw Error("Range needs two values.");
      args << a[0].toVariant() << a[1].toVariant();
      return expr + " BETWEEN ? AND ?";
    }
    if (op == "contains" || op == "excludes") {
      QString s = fold(v.toString());
      s.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
      args << "%" + s + "%";
      return expr + (op == "excludes" ? " NOT LIKE ?" : " LIKE ?") +
             " ESCAPE '\\'";
    }
    QMap<QString, QString> ops = {{"exact", "="},   {"greater", ">"},
                                  {"less", "<"},    {"atLeast", ">="},
                                  {"atMost", "<="}, {"not", "!="}};
    if (!ops.contains(op))
      throw Error("Unknown rule operator: " + op);
    args << (text ? QVariant(fold(v.toString())) : v.toVariant());
    return expr + ops[op] + "?";
  }
};
Query ruleQuery(const QJsonObject &o, const Library &db, Id owner) {
  Compiler c{db, {}, owner ? QVector<Id>{owner} : QVector<Id>{}};
  Query q;
  q.where +=
      " AND (" + c.node(o.contains("rules") ? o["rules"].toObject() : o) + ")";
  q.parameters = c.args;
  if (o.contains("sort")) {
    QStringList clauses;
    for (auto v : o["sort"].toArray()) {
      auto a = v.toObject();
      QString field = a["field"].toString();
      clauses << fieldExpr(field, true) +
                     (a["descending"].toBool() ? " DESC" : " ASC");
    }
    if (!clauses.isEmpty())
      q.order = clauses.join(',') + ",id";
  }
  q.limit = o["limit"].toInt();
  q.durationLimit = o["durationLimit"].toDouble();
  if (q.limit < 0 || q.limit > 1000000 || q.durationLimit < 0)
    throw Error("Invalid smart playlist limit.");
  return q;
}
void validateRules(const QJsonObject &o, const Library &db, Id owner) {
  ruleQuery(o, db, owner);
}
QSet<Id> ruleReferences(const QJsonObject &o) {
  QSet<Id> s;
  if (o["field"] == "playlist")
    s.insert(o["value"].toInteger());
  for (auto it = o.begin(); it != o.end(); ++it) {
    if (it.value().isObject())
      s.unite(ruleReferences(it.value().toObject()));
    if (it.value().isArray())
      for (auto v : it.value().toArray())
        if (v.isObject())
          s.unite(ruleReferences(v.toObject()));
  }
  return s;
}
QVector<Id> setOperation(const QString &op, const QVector<Id> &a,
                         const QVector<Id> &b) {
  if (op == "merge")
    return a + b;
  if (op == "reverse") {
    auto v = a;
    std::reverse(v.begin(), v.end());
    return v;
  }
  QSet<Id> bs(b.begin(), b.end()), seen;
  QVector<Id> out;
  auto all = op == "union" ? a + b : a;
  for (auto id : all) {
    if (seen.contains(id))
      continue;
    seen.insert(id);
    if ((op == "intersection" && !bs.contains(id)) ||
        (op == "difference" && bs.contains(id)))
      continue;
    out << id;
  }
  return out;
}
QVector<PlaylistMatch> findPlaylists(const Library &db, const QVector<Id> &ids,
                                     const QStringList &artists, int min,
                                     const QVector<Id> &excluded, bool guests) {
  QVector<PlaylistMatch> result;
  QSet<Id> wanted(ids.begin(), ids.end()), no(excluded.begin(), excluded.end());
  QStringList aa;
  for (auto a : artists)
    if (!aa.contains(fold(a)))
      aa << fold(a);
  for (const auto &p : db.playlists()) {
    auto contents = db.resolve(p.id);
    QSet<QString> matched;
    QVector<int> positions;
    bool reject = false;
    for (int i = 0; i < contents.size(); ++i) {
      auto id = contents[i];
      if (no.contains(id)) {
        reject = true;
        break;
      }
      bool hit = false;
      if (wanted.contains(id)) {
        matched.insert("Track " + QString::number(id));
        hit = true;
      }
      auto t = db.track(id);
      for (auto artist : aa) {
        auto credited = [&](const QString &value) {
          auto parts =
              fold(value).split(QRegularExpression("[;/]"), Qt::SkipEmptyParts);
          for (auto &part : parts)
            part = part.trimmed();
          return parts.contains(artist);
        };
        bool found = credited(t.artist) || credited(t.albumArtist) ||
                     (guests && credited(t.credits));
        if (found) {
          matched.insert(artist);
          hit = true;
        }
      }
      if (hit)
        positions << i;
    }
    if (!reject && matched.size() >= min)
      result << PlaylistMatch{p.id, positions, matched.values()};
  }
  return result;
}
} // namespace gene
