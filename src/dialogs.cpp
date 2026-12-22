// SPDX-License-Identifier: Apache-2.0
#include "dialogs.h"
#include "rules.h"
#include "scanner.h"
#include <QtConcurrent>
namespace gene {
static QDialogButtonBox *buttons(QDialog &d, QBoxLayout *l) {
  auto *b =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  l->addWidget(b);
  QObject::connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  QObject::connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  return b;
}
void Dialogs::message(QWidget *p, QString title, QString text) {
  QMessageBox::information(p, title, text);
}
bool Dialogs::confirm(QWidget *p, QString title, QString text) {
  return QMessageBox::question(p, title, text,
                               QMessageBox::Yes | QMessageBox::Cancel,
                               QMessageBox::Cancel) == QMessageBox::Yes;
}
std::optional<QString> Dialogs::name(QWidget *p, QString title,
                                     QString initial) {
  bool ok = false;
  QString n =
      QInputDialog::getText(p, title, "Name", QLineEdit::Normal, initial, &ok)
          .trimmed();
  if (!ok || n.isEmpty())
    return {};
  return n;
}
bool Dialogs::scan(QWidget *parent, Library &db, QString initial) {
  QDialog choose(parent);
  choose.setWindowTitle("Scan Selected Folders");
  choose.resize(760, 300);
  auto *l = new QVBoxLayout(&choose);
  l->addWidget(
      new QLabel("Selected folders include subfolders by default. Uncheck "
                 "Include subfolders to scan only that folder.\nLinks and "
                 "nested mounts are skipped. "
                 "Nothing is added until you review the results."));
  auto *roots = new QTableWidget(0, 2);
  roots->setHorizontalHeaderLabels({"Selected folder", "Include subfolders"});
  roots->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  l->addWidget(roots);
  auto addRoot = [&](QString path) {
    if (path.isEmpty())
      return;
    int r = roots->rowCount();
    roots->insertRow(r);
    auto item = new QTableWidgetItem(QDir::cleanPath(path));
    item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    roots->setItem(r, 0, item);
    auto recursive = new QTableWidgetItem;
    recursive->setCheckState(Qt::Checked);
    roots->setItem(r, 1, recursive);
  };
  if (!initial.isEmpty())
    addRoot(initial);
  auto *b = new QPushButton("Add Folder…");
  l->addWidget(b);
  QObject::connect(b, &QPushButton::clicked, &choose, [&] {
    addRoot(
        QFileDialog::getExistingDirectory(&choose, "Select a folder to scan"));
  });
  auto *remove = new QPushButton("Remove Selected Folder");
  l->addWidget(remove);
  QObject::connect(remove, &QPushButton::clicked, &choose, [&] {
    if (roots->currentRow() >= 0)
      roots->removeRow(roots->currentRow());
  });
  buttons(choose, l)
      ->button(QDialogButtonBox::Ok)
      ->setText("Scan These Folders");
  if (choose.exec() != QDialog::Accepted || !roots->rowCount())
    return false;
  QVector<ScanRoot> selection;
  for (int i = 0; i < roots->rowCount(); ++i) {
    auto path = roots->item(i, 0)->text();
    if (path == db.profilePath() || db.profilePath().startsWith(path + "/") ||
        path.startsWith(db.profilePath() + "/"))
      throw Error("Music folders and the private application profile must be "
                  "separate.");
    selection << ScanRoot{path, roots->item(i, 1)->checkState() == Qt::Checked,
                          SafeFile::inspect(path, true)};
  }
  QHash<QString, Track> known;
  Query all;
  all.where = "1";
  for (auto id : db.select(all)) {
    auto t = db.track(id);
    known[t.path] = t;
  }
  std::atomic_bool cancel = false;
  QProgressDialog progress("Reading selected folders…", "Cancel", 0, 0, parent);
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  QObject::connect(&progress, &QProgressDialog::canceled, &progress,
                   [&] { cancel = true; });
  QFutureWatcher<QVector<ScanItem>> watcher;
  QObject::connect(&watcher, &QFutureWatcherBase::finished, &progress,
                   &QDialog::accept);
  auto future = QtConcurrent::run([&] {
    return Scanner::scan(
        selection, known, cancel, [&](int count, const QString &file) {
          QMetaObject::invokeMethod(
              &progress,
              [&, count, file] {
                progress.setLabelText(
                    QString("Inspected %1 files\n%2").arg(count).arg(file));
              },
              Qt::QueuedConnection);
        });
  });
  watcher.setFuture(future);
  progress.exec();
  if (!future.isFinished()) {
    cancel = true;
    future.waitForFinished();
  }
  if (cancel)
    return false;
  auto items = future.result();
  QDialog review(parent);
  review.setWindowTitle("Review Scan Results");
  review.resize(1050, 600);
  auto *layout = new QVBoxLayout(&review);
  auto summary =
      new QLabel(QString("%1 inspected entries. Check only the additions or "
                         "changes you approve.\nExisting entries retain their "
                         "IDs, corrections, ratings, and playlist positions.")
                     .arg(items.size()));
  layout->addWidget(summary);
  auto *filterBar = new QHBoxLayout;
  auto *selectionFilter = new QComboBox;
  selectionFilter->setObjectName("scanReviewFilter");
  selectionFilter->setAccessibleName("Scan result selection filter");
  selectionFilter->addItems({"All", "Selected", "Not selected"});
  auto *filterLabel = new QLabel("&Show:");
  filterLabel->setBuddy(selectionFilter);
  filterBar->addWidget(filterLabel);
  filterBar->addWidget(selectionFilter);
  auto *counts = new QLabel;
  counts->setObjectName("scanReviewCounts");
  filterBar->addWidget(counts);
  filterBar->addStretch();
  layout->addLayout(filterBar);
  auto *t = new QTableWidget(items.size(), 6);
  t->setObjectName("scanReviewTable");
  t->setAccessibleName("Scan results");
  t->setHorizontalHeaderLabels(
      {"Add / update", "Group", "Title", "Artist", "Path", "Details"});
  t->setSelectionBehavior(QAbstractItemView::SelectRows);
  QVector<bool> selected;
  selected.reserve(items.size());
  int selectedCount = 0, visibleCount = items.size();
  for (int i = 0; i < items.size(); ++i) {
    auto &s = items[i];
    auto check = new QTableWidgetItem;
    check->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                    Qt::ItemIsUserCheckable);
    check->setCheckState(s.selected ? Qt::Checked : Qt::Unchecked);
    selected << s.selected;
    selectedCount += s.selected;
    if (s.group == "Error" || s.group == "Existing")
      check->setFlags(Qt::ItemIsEnabled);
    t->setItem(i, 0, check);
    QStringList values = {s.group, s.track.title, s.track.artist, s.track.path,
                          s.error};
    for (int j = 0; j < values.size(); ++j) {
      auto item = new QTableWidgetItem(values[j]);
      item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
      t->setItem(i, j + 1, item);
    }
  }
  t->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
  t->setColumnWidth(2, 180);
  t->setColumnWidth(5, 250);
  layout->addWidget(t);
  auto *selectionNote =
      new QLabel("Add Selected includes checked files hidden by the filter.");
  selectionNote->setWordWrap(true);
  layout->addWidget(selectionNote);
  auto *addSelected = buttons(review, layout)->button(QDialogButtonBox::Ok);
  auto updateCounts = [&] {
    counts->setText(QString("Showing %1 of %2 · %3 selected · %4 not selected")
                        .arg(visibleCount)
                        .arg(items.size())
                        .arg(selectedCount)
                        .arg(items.size() - selectedCount));
    addSelected->setText(QString("Add Selected (%1)").arg(selectedCount));
    addSelected->setEnabled(selectedCount > 0);
  };
  auto matches = [&](int row) {
    return selectionFilter->currentIndex() == 0 ||
           (selectionFilter->currentIndex() == 1 ? selected[row]
                                                 : !selected[row]);
  };
  QObject::connect(selectionFilter, &QComboBox::currentIndexChanged, &review,
                   [&] {
                     t->setUpdatesEnabled(false);
                     visibleCount = 0;
                     for (int row = 0; row < t->rowCount(); ++row) {
                       bool visible = matches(row);
                       t->setRowHidden(row, !visible);
                       visibleCount += visible;
                     }
                     t->setUpdatesEnabled(true);
                     updateCounts();
                   });
  QObject::connect(t, &QTableWidget::itemChanged, &review,
                   [&](QTableWidgetItem *item) {
                     if (item->column() != 0)
                       return;
                     int row = item->row();
                     bool checked = item->checkState() == Qt::Checked;
                     if (selected[row] == checked)
                       return;
                     selected[row] = checked;
                     selectedCount += checked ? 1 : -1;
                     bool visible = matches(row);
                     visibleCount += int(visible) - int(!t->isRowHidden(row));
                     t->setRowHidden(row, !visible);
                     updateCounts();
                   });
  updateCounts();
  if (review.exec() != QDialog::Accepted)
    return false;
  QVector<Track> approved;
  for (int i = 0; i < items.size(); ++i)
    if (t->item(i, 0)->checkState() == Qt::Checked &&
        items[i].group != "Error" && items[i].group != "Existing")
      approved << items[i].track;
  db.import(approved);
  if (!approved.isEmpty()) {
    auto saved = db.setting("musicRoots").toArray();
    for (const auto &root : selection)
      if (!saved.contains(root.path))
        saved << root.path;
    db.setSetting("musicRoots", saved);
  }
  return !approved.isEmpty();
}
void Dialogs::details(QWidget *p, Library &db, const QVector<Id> &ids,
                      const QString &output) {
  if (ids.isEmpty())
    return;
  auto t = db.track(ids.first());
  QDialog d(p);
  d.setWindowTitle(ids.size() == 1 ? "Track Details" : "Edit Selected Tracks");
  d.resize(650, 600);
  auto *l = new QVBoxLayout(&d);
  auto body = new QWidget;
  auto *form = new QFormLayout(body);
  auto scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(body);
  l->addWidget(scroll, 1);
  QMap<QString, QLineEdit *> fields;
  for (auto key : {"title", "artist", "albumArtist", "album", "genre",
                   "edition", "releaseKey", "tags", "notes", "credits"}) {
    auto *e = new QLineEdit(t.json()[key].toString());
    fields[key] = e;
    static const QMap<QString, QString> labels = {
        {"title", "Title"},
        {"artist", "Artist"},
        {"albumArtist", "Album artist"},
        {"album", "Album"},
        {"genre", "Genre"},
        {"edition", "Edition"},
        {"releaseKey", "Release grouping key"},
        {"tags", "Personal labels"},
        {"notes", "Notes"},
        {"credits", "Credited artists (semicolon separated)"}};
    form->addRow(labels.value(key, key), e);
  }
  form->addRow("Library ID", new QLabel(QString::number(t.id)));
  QMap<QString, QSpinBox *> numbering;
  for (auto pair : {std::pair{"track", "Track number"},
                    std::pair{"trackTotal", "Track total"},
                    std::pair{"disc", "Disc number"},
                    std::pair{"discTotal", "Disc total"}}) {
    auto number = new QSpinBox;
    number->setRange(0, 99999);
    number->setSpecialValueText("Unknown");
    number->setValue(t.json()[pair.first].toInt());
    form->addRow(pair.second, number);
    numbering[pair.first] = number;
  }
  auto rating = new QSpinBox;
  rating->setRange(0, 5);
  rating->setSpecialValueText("Unrated");
  rating->setValue(t.rating);
  form->addRow("Stars", rating);
  auto favorite = new QCheckBox("Favorite");
  favorite->setChecked(t.favorite);
  form->addRow(favorite);
  auto year = new QSpinBox;
  year->setRange(0, 9999);
  year->setValue(t.year);
  form->addRow("Release / reissue year", year);
  auto original = new QSpinBox;
  original->setRange(0, 9999);
  original->setValue(t.originalYear);
  form->addRow("Original release year", original);
  auto label = new QLabel(
      QString(
          "Source: %1 · %2 Hz · %3 channels · %4 bits · %5 kb/s\nOutput: "
          "%6\n%7\nChanges stay in this library; the source file is read-only.")
          .arg(t.codec)
          .arg(t.rate)
          .arg(t.channels)
          .arg(t.bits)
          .arg(t.bitrate / 1000)
          .arg(output, t.path));
  label->setWordWrap(true);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  l->addWidget(label);
  buttons(d, l);
  if (d.exec() != QDialog::Accepted)
    return;
  for (auto id : ids) {
    auto track = db.track(id);
    auto j = track.json();
    for (auto it = fields.begin(); it != fields.end(); ++it)
      if (ids.size() == 1 ||
          it.value()->text() != t.json()[it.key()].toString())
        j[it.key()] = it.value()->text();
    for (auto it = numbering.begin(); it != numbering.end(); ++it)
      if (ids.size() == 1 || it.value()->value() != t.json()[it.key()].toInt())
        j[it.key()] = it.value()->value();
    if (ids.size() == 1 || rating->value() != t.rating)
      j["rating"] = rating->value();
    if (ids.size() == 1 || favorite->isChecked() != t.favorite)
      j["favorite"] = favorite->isChecked();
    if (ids.size() == 1 || year->value() != t.year)
      j["year"] = year->value();
    if (ids.size() == 1 || original->value() != t.originalYear)
      j["originalYear"] = original->value();
    db.update(Track::fromJson(j));
  }
}
std::optional<QJsonObject>
Dialogs::rules(QWidget *p, Library &db, const QJsonObject &initial, Id owner) {
  QDialog d(p);
  d.setWindowTitle("Smart Playlist Rules");
  d.resize(850, 600);
  auto *l = new QVBoxLayout(&d);
  l->addWidget(new QLabel(
      "Nest All / Any groups. Date values use days. Range values use two "
      "numbers separated by a comma.\nPlaylist membership uses a playlist ID "
      "shown in Manage Playlists. Search accepts the library search syntax."));
  auto *tree = new QTreeWidget;
  tree->setHeaderLabels({"Field / group", "Comparison", "Value"});
  l->addWidget(tree);
  QStringList fields = {"title",    "artist", "albumArtist",  "album",
                        "genre",    "year",   "originalYear", "rating",
                        "favorite", "folder", "format",       "duration",
                        "plays",    "skips",  "lastPlayed",   "added",
                        "tags",     "notes",  "playlist",     "neverPlayed",
                        "search"};
  QStringList ops = {"contains", "exact",  "excludes", "greater", "less",
                     "atLeast",  "atMost", "range",    "within",  "older",
                     "empty",    "never",  "not"};
  std::function<QTreeWidgetItem *(QTreeWidgetItem *, const QJsonObject &)> add =
      [&](QTreeWidgetItem *parent, const QJsonObject &o) {
        auto *i =
            parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
        QString group = o.contains("all")   ? "all"
                        : o.contains("any") ? "any"
                                            : "";
        i->setData(0, Qt::UserRole, group);
        if (!group.isEmpty()) {
          i->setText(0, group == "all" ? "All of these" : "Any of these");
          for (auto v : o[group].toArray())
            add(i, v.toObject());
        } else {
          auto f = new QComboBox;
          f->addItems(fields);
          f->setCurrentText(
              o.contains("search") ? "search" : o["field"].toString("title"));
          tree->setItemWidget(i, 0, f);
          auto op = new QComboBox;
          op->addItems(ops);
          op->setCurrentText(o["op"].toString("contains"));
          tree->setItemWidget(i, 1, op);
          QJsonValue val = o.contains("search") ? o["search"] : o["value"];
          QString text =
              val.isArray()
                  ? QString::fromUtf8(QJsonDocument(val.toArray())
                                          .toJson(QJsonDocument::Compact))
                        .remove('[')
                        .remove(']')
                  : val.toVariant().toString();
          tree->setItemWidget(i, 2, new QLineEdit(text));
        }
        i->setExpanded(true);
        return i;
      };
  QJsonObject base =
      initial.isEmpty()
          ? QJsonObject{{"field", "rating"}, {"op", "atLeast"}, {"value", 4}}
      : initial.contains("rules") ? initial["rules"].toObject()
                                  : initial;
  if (!base.contains("all") && !base.contains("any"))
    base = QJsonObject{{"all", QJsonArray{base}}};
  auto root = add(nullptr, base);
  auto controls = new QHBoxLayout;
  l->addLayout(controls);
  for (auto text : {"Add Rule", "Add All Group", "Add Any Group", "Remove"}) {
    auto *b = new QPushButton(text);
    controls->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, &d, [&, text] {
      auto current = tree->currentItem();
      if (QString(text) == "Remove") {
        if (current && current != root)
          delete current;
        return;
      }
      if (!current || current->data(0, Qt::UserRole).toString().isEmpty())
        current = current ? current->parent() : root;
      if (!current)
        current = root;
      add(current,
          QString(text) == "Add Rule"
              ? QJsonObject{{"field", "title"},
                            {"op", "contains"},
                            {"value", ""}}
              : QJsonObject{{QString(text) == "Add All Group" ? "all" : "any",
                             QJsonArray()}});
    });
  }
  auto f = new QFormLayout;
  l->addLayout(f);
  auto sort = new QComboBox;
  sort->addItems({"lastPlayed", "title", "artist", "album", "year", "rating",
                  "added", "plays", "duration"});
  auto descending = new QCheckBox("Descending");
  auto limit = new QSpinBox;
  limit->setRange(0, 1000000);
  limit->setSpecialValueText("Unlimited tracks");
  limit->setValue(initial["limit"].toInt());
  auto duration = new QDoubleSpinBox;
  duration->setRange(0, 1000000);
  duration->setSuffix(" minutes (0 = unlimited)");
  duration->setValue(initial["durationLimit"].toDouble() / 60);
  f->addRow("Sort", sort);
  f->addRow(descending);
  f->addRow("Track limit", limit);
  f->addRow("Duration limit", duration);
  if (!initial["sort"].toArray().isEmpty()) {
    auto s = initial["sort"].toArray()[0].toObject();
    sort->setCurrentText(s["field"].toString());
    descending->setChecked(s["descending"].toBool());
  }
  std::function<QJsonObject(QTreeWidgetItem *)> read = [&](QTreeWidgetItem *i) {
    auto group = i->data(0, Qt::UserRole).toString();
    if (!group.isEmpty()) {
      QJsonArray a;
      for (int n = 0; n < i->childCount(); ++n)
        a << read(i->child(n));
      return QJsonObject{{group, a}};
    }
    auto field =
        static_cast<QComboBox *>(tree->itemWidget(i, 0))->currentText();
    auto op = static_cast<QComboBox *>(tree->itemWidget(i, 1))->currentText();
    auto text = static_cast<QLineEdit *>(tree->itemWidget(i, 2))->text();
    if (field == "search")
      return QJsonObject{{"search", text}};
    QJsonValue val = text;
    bool ok;
    double number = text.toDouble(&ok);
    if (ok)
      val = number;
    if (op == "range") {
      auto a = text.split(',');
      if (a.size() != 2)
        throw Error("A range needs two numbers.");
      val = QJsonArray{a[0].trimmed().toDouble(), a[1].trimmed().toDouble()};
    }
    return QJsonObject{{"field", field}, {"op", op}, {"value", val}};
  };
  auto result = [&] {
    return QJsonObject{{"rules", read(root)},
                       {"sort", QJsonArray{QJsonObject{
                                    {"field", sort->currentText()},
                                    {"descending", descending->isChecked()}}}},
                       {"limit", limit->value()},
                       {"durationLimit", duration->value() * 60}};
  };
  auto *preview = new QLabel;
  l->addWidget(preview);
  QTimer timer;
  timer.setInterval(300);
  QObject::connect(&timer, &QTimer::timeout, &d, [&] {
    try {
      auto ids = db.select(ruleQuery(result(), db, owner));
      double seconds = 0;
      for (auto id : ids)
        seconds += db.track(id).duration;
      preview->setText(QString("Live preview: %1 tracks · %2")
                           .arg(ids.size())
                           .arg(timeText(seconds)));
    } catch (const std::exception &e) {
      preview->setText(e.what());
    }
  });
  timer.start();
  auto box =
      new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  l->addWidget(box);
  QObject::connect(box, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  QObject::connect(box, &QDialogButtonBox::accepted, &d, [&] {
    try {
      validateRules(result(), db, owner);
      d.accept();
    } catch (const std::exception &e) {
      QMessageBox::warning(&d, "Invalid rules", e.what());
    }
  });
  if (d.exec() != QDialog::Accepted)
    return {};
  return result();
}
QVector<Id> Dialogs::choosePlaylists(QWidget *p, Library &db, bool regular) {
  QDialog d(p);
  d.setWindowTitle("Choose Playlists");
  d.resize(450, 420);
  auto *l = new QVBoxLayout(&d);
  auto *list = new QListWidget;
  list->setSelectionMode(QAbstractItemView::ExtendedSelection);
  for (auto pl : db.playlists())
    if (!regular || (!pl.smart && !pl.locked)) {
      auto i = new QListWidgetItem(pl.name + (pl.locked ? " 🔒" : ""), list);
      i->setData(Qt::UserRole, pl.id);
    }
  l->addWidget(list);
  buttons(d, l);
  if (d.exec() != QDialog::Accepted)
    return {};
  QVector<Id> ids;
  for (auto i : list->selectedItems())
    ids << i->data(Qt::UserRole).toLongLong();
  return ids;
}
QVector<Id> Dialogs::orderedPlaylists(QWidget *parent, Library &db,
                                      const QVector<Id> &ids) {
  if (ids.size() < 2)
    return ids;
  QDialog dialog(parent);
  dialog.setWindowTitle("Choose Playlist Order");
  dialog.resize(500, 450);
  auto layout = new QVBoxLayout(&dialog);
  auto list = new QListWidget;
  list->setDragDropMode(QAbstractItemView::InternalMove);
  for (auto id : ids) {
    auto item = new QListWidgetItem(db.playlist(id).name, list);
    item->setData(Qt::UserRole, id);
  }
  layout->addWidget(list);
  for (auto pair : {std::pair{"Move Up", -1}, std::pair{"Move Down", 1}}) {
    auto button = new QPushButton(pair.first);
    layout->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, &dialog, [=] {
      int row = list->currentRow(), next = row + pair.second;
      if (row >= 0 && next >= 0 && next < list->count()) {
        auto item = list->takeItem(row);
        list->insertItem(next, item);
        list->setCurrentItem(item);
      }
    });
  }
  buttons(dialog, layout);
  if (dialog.exec() != QDialog::Accepted)
    return {};
  QVector<Id> ordered;
  for (int i = 0; i < list->count(); ++i)
    ordered << list->item(i)->data(Qt::UserRole).toLongLong();
  return ordered;
}
void Dialogs::versions(QWidget *p, Library &db, Id id) {
  auto versions = db.versions(id);
  QStringList labels;
  for (auto o : versions)
    labels << QString("Revision %1 · %2 · %3 entries")
                  .arg(o["version"].toInt())
                  .arg(QDateTime::fromSecsSinceEpoch(o["created"].toInteger())
                           .toString())
                  .arg(o["tracks"].toArray().size());
  bool ok;
  auto text = QInputDialog::getItem(p, "Playlist Versions", "Choose a version",
                                    labels, 0, false, &ok);
  if (!ok)
    return;
  auto o = versions[labels.indexOf(text)];
  QStringList titles;
  for (auto n : o["tracks"].toArray())
    titles << db.track(n.toInteger()).title;
  QMessageBox box(p);
  box.setWindowTitle("Preview Version");
  box.setText(o["name"].toString() + "\n" + titles.join('\n'));
  box.setDetailedText(
      QString::fromUtf8(QJsonDocument(o["rules"].toObject()).toJson()));
  auto *copy = box.addButton("Restore as Copy", QMessageBox::AcceptRole);
  auto *replace =
      box.addButton("Restore as New Revision", QMessageBox::DestructiveRole);
  box.addButton(QMessageBox::Cancel);
  box.exec();
  if (box.clickedButton() == copy)
    db.restoreVersion(id, o["version"].toInt(), true);
  else if (box.clickedButton() == replace &&
           confirm(p, "Restore Playlist",
                   "Replace the current list with this version? A new revision "
                   "will be saved."))
    db.restoreVersion(id, o["version"].toInt(), false);
}
void Dialogs::managePlaylists(QWidget *p, Library &db,
                              std::function<void(const QVector<Id> &)> play,
                              std::function<void(Id)> open) {
  QDialog d(p);
  d.setWindowTitle("Manage Playlists");
  d.resize(950, 580);
  auto *l = new QVBoxLayout(&d);
  auto *filters = new QHBoxLayout;
  l->addLayout(filters);
  auto *search = new QLineEdit;
  search->setPlaceholderText("Filter names");
  filters->addWidget(search);
  auto *type = new QComboBox;
  type->addItems({"All types", "Regular", "Smart"});
  filters->addWidget(type);
  auto *empty = new QCheckBox("Empty only");
  filters->addWidget(empty);
  auto *dateEnabled = new QCheckBox("Edited before");
  filters->addWidget(dateEnabled);
  auto *date = new QDateEdit(QDate::currentDate());
  date->setCalendarPopup(true);
  filters->addWidget(date);
  auto *t = new QTableWidget(0, 6);
  t->setHorizontalHeaderLabels(
      {"Name", "ID", "Kind", "Entries", "Edited", "Lock"});
  t->setSelectionBehavior(QAbstractItemView::SelectRows);
  t->setSelectionMode(QAbstractItemView::ExtendedSelection);
  t->setEditTriggers(QAbstractItemView::NoEditTriggers);
  t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  l->addWidget(t);
  auto refresh = [&] {
    t->setRowCount(0);
    for (auto pl : db.playlists()) {
      auto count = db.resolve(pl.id).size();
      if (!fold(pl.name).contains(fold(search->text())) ||
          (type->currentIndex() == 1 && pl.smart) ||
          (type->currentIndex() == 2 && !pl.smart) ||
          (empty->isChecked() && count) ||
          (dateEnabled->isChecked() &&
           QDateTime::fromSecsSinceEpoch(pl.edited).date() >= date->date()))
        continue;
      int r = t->rowCount();
      t->insertRow(r);
      QStringList values = {
          pl.name,
          QString::number(pl.id),
          pl.smart ? "Smart" : "Regular",
          QString::number(count),
          QDateTime::fromSecsSinceEpoch(pl.edited).toString("yyyy-MM-dd hh:mm"),
          pl.locked ? "Locked" : "Unlocked"};
      for (int c = 0; c < values.size(); ++c)
        t->setItem(r, c, new QTableWidgetItem(values[c]));
      t->item(r, 0)->setData(Qt::UserRole, pl.id);
    }
  };
  auto selected = [&] {
    QVector<Id> v;
    auto rows = t->selectionModel()->selectedRows();
    std::sort(rows.begin(), rows.end(),
              [](auto a, auto b) { return a.row() < b.row(); });
    for (auto r : rows)
      v << t->item(r.row(), 0)->data(Qt::UserRole).toLongLong();
    return v;
  };
  QObject::connect(search, &QLineEdit::textChanged, &d, refresh);
  QObject::connect(type, &QComboBox::currentIndexChanged, &d, refresh);
  QObject::connect(empty, &QCheckBox::toggled, &d, refresh);
  QObject::connect(dateEnabled, &QCheckBox::toggled, &d, refresh);
  QObject::connect(date, &QDateEdit::dateChanged, &d, refresh);
  auto bar = new QGridLayout;
  l->addLayout(bar);
  int index = 0;
  auto button = [&](QString name, std::function<void()> fn) {
    auto *b = new QPushButton(name);
    bar->addWidget(b, index / 6, index % 6);
    ++index;
    QObject::connect(b, &QPushButton::clicked, &d, [&, fn] {
      try {
        fn();
        refresh();
      } catch (const std::exception &e) {
        QMessageBox::warning(&d, "Playlist operation", e.what());
      }
    });
    return b;
  };
  button("Open", [&] {
    auto v = selected();
    if (!v.isEmpty()) {
      open(v[0]);
      d.accept();
    }
  });
  button("Play Together", [&] {
    auto ids = orderedPlaylists(&d, db, selected());
    if (!ids.isEmpty())
      play(ids);
  });
  button("Rename", [&] {
    for (auto id : selected()) {
      auto pl = db.playlist(id);
      auto n = name(&d, "Rename Playlist", pl.name);
      if (n) {
        pl.name = *n;
        db.editPlaylist(pl);
      }
    }
  });
  button("Lock / Unlock", [&] {
    for (auto id : selected()) {
      auto pl = db.playlist(id);
      db.lockPlaylist(id, !pl.locked);
    }
  });
  button("Versions…", [&] {
    auto v = selected();
    if (!v.isEmpty())
      versions(&d, db, v[0]);
  });
  auto *del = button("Delete Playlists", [&] {
    auto ids = selected();
    ids.erase(std::remove_if(ids.begin(), ids.end(),
                             [&](Id id) { return db.playlist(id).locked; }),
              ids.end());
    if (ids.isEmpty())
      throw Error("Select unlocked playlists.");
    QStringList names;
    for (auto id : ids)
      names << db.playlist(id).name;
    if (confirm(&d, "Delete Playlists",
                QString("Delete these %1 playlists? Music, ratings, history, "
                        "and the active queue stay intact.\n\n%2")
                    .arg(ids.size())
                    .arg(names.join('\n'))))
      db.deletePlaylists(ids);
  });
  del->setShortcut(QKeySequence::Delete);
  button("Undo", [&] { db.undo(); });
  for (auto op : {"Clone", "Reverse", "Merge", "Union", "Intersection",
                  "Difference", "Remove repeats", "Compare", "Split"})
    button(op, [&, op] {
      auto v = orderedPlaylists(&d, db, selected());
      if (v.isEmpty())
        return;
      auto a = db.resolve(v[0]),
           b = v.size() > 1 ? db.resolve(v[1]) : QVector<Id>{};
      QString operation = QString(op).toLower();
      if (operation == "compare") {
        QSet<Id> keys(a.begin(), a.end());
        keys.unite(QSet<Id>(b.begin(), b.end()));
        QStringList lines;
        for (auto id : keys)
          lines << QString("%1 — A: %2, B: %3")
                       .arg(db.track(id).title)
                       .arg(a.count(id))
                       .arg(b.count(id));
        message(&d, "Compare Playlists", lines.join('\n'));
        return;
      }
      if (operation == "split") {
        bool ok;
        int row = QInputDialog::getInt(
            &d, "Split Playlist", "Split before position",
            qMax(1, int(a.size() / 2)), 1, qMax(1, int(a.size())), 1, &ok);
        if (ok && confirm(&d, "Preview Split",
                          QString("Create two copies with %1 and %2 entries?")
                              .arg(row - 1)
                              .arg(a.size() - row + 1))) {
          db.createPlaylist(db.playlist(v[0]).name + " — Part 1",
                            a.mid(0, row - 1));
          db.createPlaylist(db.playlist(v[0]).name + " — Part 2",
                            a.mid(row - 1));
        }
        return;
      }
      if (operation == "merge" || operation == "union") {
        b.clear();
        for (int i = 1; i < v.size(); ++i)
          b += db.resolve(v[i]);
      }
      auto result =
          operation == "clone"
              ? a
              : setOperation(
                    operation == "remove repeats" ? "union" : operation, a, b);
      if (operation == "remove repeats") {
        QDialog review(&d);
        review.setWindowTitle("Choose Occurrences to Keep");
        auto layout = new QVBoxLayout(&review);
        auto list = new QListWidget;
        layout->addWidget(list);
        QSet<Id> seen;
        for (int row = 0; row < a.size(); ++row) {
          auto item = new QListWidgetItem(
              QString::number(row + 1) + " · " + db.track(a[row]).title, list);
          item->setCheckState(seen.contains(a[row]) ? Qt::Unchecked
                                                    : Qt::Checked);
          seen.insert(a[row]);
        }
        buttons(review, layout);
        if (review.exec() != QDialog::Accepted)
          return;
        result.clear();
        for (int row = 0; row < a.size(); ++row)
          if (list->item(row)->checkState() == Qt::Checked)
            result << a[row];
      }
      QStringList preview;
      for (int i = 0; i < result.size(); ++i)
        preview << QString::number(i + 1) + " · " + db.track(result[i]).title;
      if (confirm(&d, "Preview Playlist Operation",
                  QString("%1 creates a new list with %2 entries. Source lists "
                          "remain intact.")
                          .arg(op)
                          .arg(result.size()) +
                      "\n\n" + preview.join('\n'))) {
        auto n = name(&d, "Name Result", db.playlist(v[0]).name + " — " + op);
        if (n)
          db.createPlaylist(*n, result);
      }
    });
  refresh();
  auto *close = new QDialogButtonBox(QDialogButtonBox::Close);
  l->addWidget(close);
  QObject::connect(close, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  d.exec();
}
void Dialogs::duplicates(QWidget *p, Library &db) {
  auto pairs = db.duplicates();
  QDialog d(p);
  d.setWindowTitle("Review Duplicates");
  d.resize(1050, 500);
  auto *l = new QVBoxLayout(&d);
  l->addWidget(
      new QLabel("Metadata similarities are suggestions. Different editions "
                 "and recordings remain separate.\nByte comparison reads only "
                 "the two selected known files. No files are deleted."));
  auto *t = new QTableWidget(pairs.size(), 3);
  t->setHorizontalHeaderLabels({"Recording A", "Recording B", "Status"});
  auto describe = [&](Id id) {
    auto x = db.track(id);
    return QString("%1 — %2\n%3 · %4 · %5 · %6 kb/s\n%7")
        .arg(x.title, x.artist, x.edition, x.codec, timeText(x.duration))
        .arg(x.bitrate / 1000)
        .arg(x.path);
  };
  for (int i = 0; i < pairs.size(); ++i) {
    t->setItem(i, 0, new QTableWidgetItem(describe(pairs[i].first)));
    t->setItem(i, 1, new QTableWidgetItem(describe(pairs[i].second)));
    t->setItem(i, 2, new QTableWidgetItem("Possible variant — not compared"));
    t->setRowHeight(i, 80);
  }
  t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  t->setEditTriggers(QAbstractItemView::NoEditTriggers);
  l->addWidget(t);
  auto bar = new QHBoxLayout;
  l->addLayout(bar);
  for (auto name : {"Compare Bytes", "Keep Both / Dismiss",
                    "Remove A from Library", "Remove B from Library"}) {
    auto *b = new QPushButton(name);
    bar->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, &d, [&, name] {
      try {
        int r = t->currentRow();
        if (r < 0)
          return;
        auto pair = pairs[r];
        if (QString(name) == "Compare Bytes") {
          auto a = db.track(pair.first), b = db.track(pair.second);
          bool equal =
              SafeFile::equalFiles(a.path, a.identity, b.path, b.identity);
          t->item(r, 2)->setText(
              equal ? "Verified byte-identical"
                    : "Different bytes — keep variant distinction");
        } else if (QString(name).startsWith("Keep")) {
          db.dismissDuplicate(pair.first, pair.second);
          t->item(r, 2)->setText("Dismissed; both retained");
        } else if (confirm(&d, "Remove from Library",
                           "Retain the source file and recoverable playlist "
                           "positions? Undo is available.")) {
          db.removeTracks(
              {QString(name).contains(" A ") ? pair.first : pair.second});
          t->item(r, 2)->setText("Library removal; file retained");
        }
      } catch (const std::exception &e) {
        QMessageBox::warning(&d, "Comparison", e.what());
      }
    });
  }
  d.exec();
}
void Dialogs::history(QWidget *p, Library &db) {
  QDialog d(p);
  d.setWindowTitle("Private Listening History");
  d.resize(950, 550);
  auto *l = new QVBoxLayout(&d);
  auto *search = new QLineEdit;
  search->setPlaceholderText("Filter date, song, artist, or album");
  l->addWidget(search);
  auto *t = new QTableWidget(0, 7);
  t->setHorizontalHeaderLabels(
      {"Date", "Title", "Artist", "Album", "Listened", "Play", "Skip"});
  t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  l->addWidget(t);
  auto refresh = [&] {
    t->setRowCount(0);
    for (auto e : db.history()) {
      auto tr = db.track(e["track"].toInteger());
      QStringList v = {QDateTime::fromSecsSinceEpoch(e["time"].toInteger())
                           .toString("yyyy-MM-dd hh:mm"),
                       tr.title,
                       tr.artist,
                       tr.album,
                       timeText(e["listened"].toDouble()),
                       e["played"].toBool() ? "Yes" : "",
                       e["skipped"].toBool() ? "Yes" : ""};
      if (!fold(v.join(' ')).contains(fold(search->text())))
        continue;
      int r = t->rowCount();
      t->insertRow(r);
      for (int c = 0; c < v.size(); ++c)
        t->setItem(r, c, new QTableWidgetItem(v[c]));
    }
  };
  QObject::connect(search, &QLineEdit::textChanged, &d, refresh);
  auto *pause = new QCheckBox(
      "Pause history (also stops automatic position and shuffle saving)");
  pause->setChecked(db.setting("historyPaused", false).toBool());
  l->addWidget(pause);
  QObject::connect(pause, &QCheckBox::toggled, &d,
                   [&](bool on) { db.setSetting("historyPaused", on); });
  auto *row = new QHBoxLayout;
  l->addLayout(row);
  auto *from = new QDateEdit(QDate::currentDate().addDays(-30));
  auto *to = new QDateEdit(QDate::currentDate());
  row->addWidget(from);
  row->addWidget(to);
  auto *clear = new QPushButton("Clear Date Range");
  row->addWidget(clear);
  auto *all = new QPushButton("Clear All History");
  row->addWidget(all);
  QObject::connect(clear, &QPushButton::clicked, &d, [&] {
    if (confirm(&d, "Clear History",
                "Clear listening events in this date range and recompute "
                "statistics? Ratings and favorites stay intact.")) {
      db.clearHistory(from->date().startOfDay().toSecsSinceEpoch(),
                      to->date().addDays(1).startOfDay().toSecsSinceEpoch() -
                          1);
      refresh();
    }
  });
  QObject::connect(all, &QPushButton::clicked, &d, [&] {
    if (confirm(&d, "Clear All History",
                "Clear every listening event and statistic? Ratings and "
                "favorites stay intact.")) {
      db.clearHistory();
      refresh();
    }
  });
  refresh();
  d.exec();
}
void Dialogs::collections(QWidget *p, Library &db,
                          const QVector<Id> &selected) {
  auto n = name(p, "Album Collection");
  if (!n)
    return;
  QStringList releases = db.collections().value(*n);
  for (auto id : selected) {
    auto t = db.track(id);
    if (!releases.contains(t.releaseKey))
      releases << t.releaseKey;
  }
  db.saveCollection(*n, releases);
}
void DropList::dragEnterEvent(QDragEnterEvent *e) {
  if (e->mimeData()->hasFormat("application/x-gene-track-ids"))
    e->acceptProposedAction();
  else
    QListWidget::dragEnterEvent(e);
}
void DropList::dragMoveEvent(QDragMoveEvent *e) {
  if (e->mimeData()->hasFormat("application/x-gene-track-ids"))
    e->acceptProposedAction();
  else
    QListWidget::dragMoveEvent(e);
}
void DropList::dropEvent(QDropEvent *e) {
  if (e->mimeData()->hasFormat("application/x-gene-track-ids")) {
    emit tracksDropped(
        jsonIds(QJsonDocument::fromJson(
                    e->mimeData()->data("application/x-gene-track-ids"))
                    .array()));
    e->acceptProposedAction();
  } else
    QListWidget::dropEvent(e);
}
} // namespace gene
