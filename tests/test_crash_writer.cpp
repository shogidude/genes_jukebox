// SPDX-License-Identifier: Apache-2.0
#include "library.h"
#include <cstdlib>
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().size() != 3)
    return 2;
  gene::Library db(app.arguments()[1], false);
  db.transaction([&] {
    if (app.arguments()[2] == "import")
      db.sql("INSERT INTO tracks(path,data) "
             "VALUES('/fictional/"
             "interrupted.flac','{\"title\":\"Uncommitted\"}')");
    else {
      db.sql("CREATE TABLE incomplete_upgrade(value TEXT)");
      db.sql("PRAGMA user_version=3");
    }
    std::_Exit(
        71); // Simulate power/process loss before the transaction commits.
  });
}
