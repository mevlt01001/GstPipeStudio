// filewatch.h – tells when a file changed on the disk.
// Secret (C17): how Qt is made to tell it: editors and the studio replace a
// file instead of writing into it, after which Qt watches nothing, so its
// folder is watched too; what comes in a burst is told once, when it is over.
// It may tell of what was no change: who listens looks at the file.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_QTUI_FILEWATCH_H_
#define GPS_V3_QTUI_FILEWATCH_H_

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

namespace gps::qtui {

class FileWatch : public QObject {
  Q_OBJECT

 public:
  explicit FileWatch(QObject* parent = nullptr);

  void Watch(const QString& file);  // this one from now on; "": none

 signals:
  void Changed();

 private:
  void Hold();  // the file again, when it is a new one of its name

  QString file_;
  QFileSystemWatcher watcher_;
  QTimer settle_;
};

}  // namespace gps::qtui

#endif  // GPS_V3_QTUI_FILEWATCH_H_
