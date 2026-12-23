// backups.h – hot exit's backups: the documents not saved, kept in a folder,
// so that quitting asks nothing and a crash loses little.
// Secret (C25, hot exit): the folder's files. A backup is two: <id>.conf, the
// document's text, written first, and <id>.path, the file it is of ("": it is
// in none), written last; one without its .path is not a backup yet.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_BACKUPS_BACKUPS_H_
#define GPS_V3_DOC_BACKUPS_BACKUPS_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gps::doc {

struct Backup {
  std::string id;
  std::string path;  // absolute; "": in no file
  std::string text;  // the document, as a .conf
  std::optional<std::string> file_text =
      {};  // what the file held when it was last read or written
};

class Backups {
 public:
  explicit Backups(std::string folder)  // absolute; made when written to
      : folder_(std::move(folder)) {}

  std::string NewId() const;  // that no backup in the folder has
  std::optional<std::string> Write(const Backup& backup);  // why not
  void Remove(const std::string& id);
  std::vector<Backup> List() const;  // by id: in the order they were made

 private:
  std::string folder_;
};

}  // namespace gps::doc

#endif  // GPS_V3_DOC_BACKUPS_BACKUPS_H_
