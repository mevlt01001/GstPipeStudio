// filewatch_test.cc – qtui.filewatch: written into, replaced, removed, back.
// SPDX-License-Identifier: MIT
#include "qtui/filewatch.h"

#include <cstdio>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QIODevice>
#include <QObject>
#include <QSaveFile>
#include <QString>
#include <QTemporaryDir>
#include <QTest>

#include "testing/check.h"

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  const QTemporaryDir folder;
  const QString path = folder.filePath("a.conf");
  const auto write = [](auto&& file, const QByteArray& bytes) {
    GPS_CHECK(file.open(QIODevice::WriteOnly));
    file.write(bytes);
  };
  write(QFile(path), "one");
  gps::qtui::FileWatch watch;
  int told = 0;
  QObject::connect(&watch, &gps::qtui::FileWatch::Changed, [&] { ++told; });
  watch.Watch(path);
  const auto heard = [&] {
    const bool yes = QTest::qWaitFor([&] { return told > 0; });
    QTest::qWait(300);  // the burst is over
    const bool once = told == 1;
    told = 0;
    return yes && once;
  };

  std::puts("-- written into; replaced, and the new one too");
  write(QFile(path), "two");
  GPS_CHECK(heard());
  for (int i = 0; i < 2; ++i) {
    QSaveFile file(path);
    write(file, "three");
    GPS_CHECK(file.commit());
    GPS_CHECK(heard());
  }
  std::puts("-- removed, and back");
  GPS_CHECK(QFile::remove(path) && heard());
  write(QFile(path), "four");
  GPS_CHECK(heard());
  std::puts("-- no longer watched");
  watch.Watch("");
  write(QFile(path), "five");
  QTest::qWait(400);
  GPS_CHECK(told == 0);
  return gps::testing::Finish("filewatch_test");
}
