// background_test.cc – work runs off the GUI thread, done back on it; an object
// that goes while work runs waits for it and calls no done.
// SPDX-License-Identifier: MIT
#include "qtui/background.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include <QCoreApplication>
#include <QThread>
#include <QTimer>

#include "testing/check.h"

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  QThread* const gui = QThread::currentThread();

  std::puts("-- work off the GUI thread, done on it, in order of their ends");
  {
    gps::qtui::Background background;
    QThread* work_thread = nullptr;
    QThread* done_thread = nullptr;
    int result = 0;
    int dones = 0;
    background.Run(
        [&] {
          work_thread = QThread::currentThread();
          result = 42;
        },
        [&] {
          done_thread = QThread::currentThread();
          ++dones;
        });
    background.Run([] {}, [&] { ++dones; });
    GPS_CHECK_EQ(background.running(), 2);
    QTimer::singleShot(5000, [] { QCoreApplication::exit(1); });
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
      if (dones == 2) QCoreApplication::exit(0);
    });
    poll.start(5);
    GPS_CHECK_EQ(QCoreApplication::exec(), 0);
    GPS_CHECK(work_thread != nullptr && work_thread != gui);
    GPS_CHECK(done_thread == gui);
    GPS_CHECK_EQ(result, 42);
    GPS_CHECK_EQ(background.running(), 0);
  }

  std::puts("-- gone while work runs: waits for it, calls no done");
  {
    std::atomic<bool> worked{false};
    bool done = false;
    {
      gps::qtui::Background background;
      background.Run(
          [&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            worked = true;
          },
          [&] { done = true; });
    }
    GPS_CHECK(worked);
    QCoreApplication::processEvents();
    GPS_CHECK(!done);
  }
  return gps::testing::Finish("background_test");
}
