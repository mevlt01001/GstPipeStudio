// backups.h – hot exit's backups: the documents not saved, kept in a folder, so
// that quitting asks nothing and a crash loses little.
// Secret: the folder's files. A backup is two: <id>.conf, the document's text,
// written first, and <id>.path, the file it is of ("": it is in none), written
// last; one without its .path is not a backup yet. A third, <id>.lock, is held
// by the running program whose document it is.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_BACKUPS_BACKUPS_H_
#define GPS_DOC_BACKUPS_BACKUPS_H_

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "os/lock/lock.h"

namespace gps::doc {

struct Backup {
  std::string id;
  std::string path;  // absolute; "": in no file
  std::string text;  // the document, as a .conf
  std::optional<std::string> file_text =
      {};               // what the file held when it was last read or written
  bool held = false;    // it came from somewhere else and was not checked yet
  bool in_use = false;  // List: a running program has the document open
};

class Backups {
 public:
  explicit Backups(std::string folder)  // absolute; made when written to
      : folder_(std::move(folder)) {}

  std::string NewId();  // that no backup in the folder has; it is this one's
  std::optional<std::string> Write(const Backup& backup);  // why not
  void Remove(const std::string& id);
  std::vector<Backup> List() const;  // by id: in the order they were made
  // Those that no running program has open, which are this one's from now on:
  // of two windows that start, one gets them.
  std::vector<Backup> TakeLeft();

 private:
  std::string folder_;
  std::map<std::string, os::Lock> mine_;  // by id
};

}  // namespace gps::doc

#endif  // GPS_DOC_BACKUPS_BACKUPS_H_
