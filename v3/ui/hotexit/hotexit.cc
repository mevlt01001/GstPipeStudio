// hotexit.cc – see hotexit.h.
// SPDX-License-Identifier: MIT
#include "ui/hotexit/hotexit.h"

#include <functional>
#include <string>
#include <utility>

#include <QTimer>

#include "doc/backups/backups.h"
#include "doc/conffile/conffile.h"
#include "doc/session/session.h"

namespace gps::ui {

HotExit::HotExit(doc::Backups& backups, const doc::Session& session,
                 std::function<void(const std::string&)> say)
    : backups_(backups), session_(session), say_(std::move(say)) {
  timer_.setSingleShot(true);
  timer_.setInterval(kDelayMs);
  QObject::connect(&timer_, &QTimer::timeout, [this] { Flush(); });
}

void HotExit::Changed() { timer_.start(); }

void HotExit::Flush() {
  timer_.stop();
  if (!session_.modified()) {
    if (!id_.empty()) backups_.Remove(id_);
    id_.clear();
    return;
  }
  if (id_.empty()) id_ = backups_.NewId();
  if (auto why = backups_.Write(
          {id_, session_.path(), doc::WriteConf(session_.graph())})) {
    say_("Not backed up: " + *why);
  }
}

void HotExit::Drop() {
  timer_.stop();
  if (!id_.empty()) backups_.Remove(id_);
  id_.clear();
}

void HotExit::ContinueFrom(const std::string& id) { id_ = id; }

}  // namespace gps::ui
