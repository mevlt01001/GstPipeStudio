// backups.cc – see backups.h.
// SPDX-License-Identifier: MIT
#include "doc/backups/backups.h"

#include <chrono>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "os/files/files.h"
#include "os/lock/lock.h"

namespace gps::doc {

std::string Backups::NewId() {
  os::MakeFolder(folder_);  // Write says why, when it cannot
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();
  for (int n = 0;; ++n) {
    char id[48];
    std::snprintf(id, sizeof id, "%015lld-%d", static_cast<long long>(ms), n);
    const std::string stem = folder_ + "/" + id;
    if (os::Exists(stem + ".conf") || os::Exists(stem + ".path")) continue;
    if (auto lock = os::Lock::Take(stem + ".lock")) {
      mine_.insert_or_assign(id, std::move(*lock));
      return id;
    }
    // No lock can be made there: Write says why.
    if (!os::Exists(stem + ".lock")) return id;
  }
}

std::optional<std::string> Backups::Write(const Backup& backup) {
  const std::string stem = folder_ + "/" + backup.id;
  if (auto why = os::WriteFileAtomic(stem + ".conf", backup.text)) return why;
  if (!backup.file_text) {
    os::Remove(stem + ".file");
  } else if (auto why =
                 os::WriteFileAtomic(stem + ".file", *backup.file_text)) {
    return why;
  }
  if (!backup.held) {
    os::Remove(stem + ".held");
  } else if (auto why = os::WriteFileAtomic(stem + ".held", "")) {
    return why;
  }
  return os::WriteFileAtomic(stem + ".path", backup.path);
}

void Backups::Remove(const std::string& id) {
  os::Remove(folder_ + "/" + id + ".path");  // not a backup from here on
  os::Remove(folder_ + "/" + id + ".conf");
  os::Remove(folder_ + "/" + id + ".file");
  os::Remove(folder_ + "/" + id + ".held");
  os::Remove(folder_ + "/" + id + ".lock");
  mine_.erase(id);
}

std::vector<Backup> Backups::List() const {
  std::vector<Backup> list;
  for (const std::string& file : os::FilesIn(folder_, ".path")) {
    const std::string stem = file.substr(0, file.size() - 5);
    const auto path = os::ReadFile(file);
    const auto text = os::ReadFile(stem + ".conf");
    if (!path || !text) continue;
    list.push_back({stem.substr(stem.rfind('/') + 1), *path, *text,
                    os::ReadFile(stem + ".file"), os::Exists(stem + ".held"),
                    os::Lock::Held(stem + ".lock")});
  }
  return list;
}

std::vector<Backup> Backups::TakeLeft() {
  std::vector<Backup> left;
  for (Backup& backup : List()) {
    if (backup.in_use) continue;
    auto lock = os::Lock::Take(folder_ + "/" + backup.id + ".lock");
    if (!lock) continue;
    mine_.insert_or_assign(backup.id, std::move(*lock));
    left.push_back(std::move(backup));
  }
  return left;
}

}  // namespace gps::doc
