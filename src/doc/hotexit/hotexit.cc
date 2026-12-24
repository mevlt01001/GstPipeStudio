// hotexit.cc – see hotexit.h.
// SPDX-License-Identifier: MIT
#include "doc/hotexit/hotexit.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>

#include "doc/backups/backups.h"
#include "doc/conffile/conffile.h"
#include "doc/session/session.h"
#include "os/clock/clock.h"

namespace gps::doc {

void HotExit::Changed(os::Moment now) { due_ = now + kWait; }

std::optional<std::chrono::milliseconds> HotExit::DueIn(os::Moment now) const {
  if (!due_) return std::nullopt;
  return std::max(std::chrono::milliseconds(0),
                  std::chrono::ceil<std::chrono::milliseconds>(*due_ - now));
}

std::optional<std::string> HotExit::Write(const Session& session,
                                           bool held) {
  due_.reset();
  if (!session.modified()) {
    Drop();
    return std::nullopt;
  }
  if (id_.empty()) id_ = backups_.NewId();
  return backups_.Write({id_, session.path(), WriteConf(session.graph()),
                         session.FileText(), held});
}

void HotExit::Drop() {
  due_.reset();
  if (!id_.empty()) backups_.Remove(id_);
  id_.clear();
}

void HotExit::ContinueFrom(const std::string& id) { id_ = id; }

}  // namespace gps::doc
