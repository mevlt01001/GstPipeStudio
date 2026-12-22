// filewatch.cc – see filewatch.h.
// SPDX-License-Identifier: MIT
#include "qtui/filewatch.h"

#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace gps::qtui {
namespace {

constexpr int kSettleMs = 200;

}  // namespace

FileWatch::FileWatch(QObject* parent) : QObject(parent) {
  settle_.setSingleShot(true);
  settle_.setInterval(kSettleMs);
  connect(&watcher_, &QFileSystemWatcher::fileChanged, this,
          [this] { settle_.start(); });
  connect(&watcher_, &QFileSystemWatcher::directoryChanged, this,
          [this] { settle_.start(); });
  connect(&settle_, &QTimer::timeout, this, [this] {
    Hold();
    emit Changed();
  });
}

void FileWatch::Watch(const QString& file) {
  if (file == file_) return;
  const QStringList watched = watcher_.files() + watcher_.directories();
  if (!watched.empty()) watcher_.removePaths(watched);
  settle_.stop();
  file_ = file;
  if (file_.isEmpty()) return;
  watcher_.addPath(QFileInfo(file_).path());
  Hold();
}

void FileWatch::Hold() {
  if (!watcher_.files().contains(file_) && QFileInfo::exists(file_)) {
    watcher_.addPath(file_);
  }
}

}  // namespace gps::qtui
