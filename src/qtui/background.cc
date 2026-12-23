// background.cc – see background.h.
// SPDX-License-Identifier: MIT
#include "qtui/background.h"

#include <functional>
#include <memory>
#include <utility>

#include <QMetaObject>
#include <QObject>
#include <QThread>
#include <Qt>

namespace gps::qtui {

Background::Background() : receiver_(std::make_unique<QObject>()) {}

Background::~Background() {
  for (const auto& thread : threads_) thread->wait();
}

void Background::Run(std::function<void()> work, std::function<void()> done) {
  auto self = std::make_shared<QThread*>(nullptr);  // known once it is made
  QObject* receiver = receiver_.get();
  std::unique_ptr<QThread> thread(
      QThread::create([this, receiver, self, work = std::move(work),
                       done = std::move(done)]() mutable {
        work();
        QMetaObject::invokeMethod(
            receiver,
            [this, self, done = std::move(done)] {
              Ended(*self);
              done();
            },
            Qt::QueuedConnection);
      }));
  *self = thread.get();
  thread->start();
  threads_.push_back(std::move(thread));
}

void Background::Ended(QThread* thread) {
  thread->wait();  // its last step was the call that brought us here
  std::erase_if(threads_,
                [thread](const auto& t) { return t.get() == thread; });
}

}  // namespace gps::qtui
