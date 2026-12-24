// worker.cc – see worker.h.
// SPDX-License-Identifier: MIT
#include "engine/supervisor/worker.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "engine/api/api.h"
#include "os/clock/clock.h"
#include "os/process/process.h"
#include "wire/wire.h"

namespace gps::engine::supervised {
namespace {

const char* const kCutOffText =
    "cut off before its end: a file it was writing may not be complete";
const char* const kHung = "the engine worker stopped answering and was ended";

}  // namespace

std::variant<std::unique_ptr<Worker>, std::string> Worker::Start(
    const std::string& path, const os::Env& env) {
  int io[2], err[2];
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, io) != 0) {
    return std::string("the engine worker could not start: ") +
           std::strerror(errno);
  }
  if (pipe2(err, O_CLOEXEC) != 0) {
    const int why = errno;
    close(io[0]), close(io[1]);
    return std::string("the engine worker could not start: ") +
           std::strerror(why);
  }
  auto started = os::Process::Start({{path}, env, io[1], io[1], err[1]});
  close(io[1]), close(err[1]);
  if (auto* why = std::get_if<std::string>(&started)) {
    close(io[0]), close(err[0]);
    return "the engine worker " + path + " could not start: " + *why;
  }
  fcntl(io[0], F_SETFL, O_NONBLOCK);
  fcntl(err[0], F_SETFL, O_NONBLOCK);
  return std::unique_ptr<Worker>(
      new Worker(std::move(std::get<std::unique_ptr<os::Process>>(started)),
                 io[0], err[0]));
}

Worker::~Worker() {
  close(io_);  // an idle worker ends at the end of its input
  if (!process_->WaitExit(200)) {
    process_->Signal(SIGTERM);
    if (!process_->WaitExit(kKillAfterTermMs)) Kill();
  }
  close(err_);
}

void Worker::Kill() {
  process_->Signal(SIGKILL);
  process_->WaitExit(-1);
}

bool Worker::Alive() { return !process_->WaitExit(0); }

void Worker::Send(std::string& text) {
  while (!text.empty()) {
    const ssize_t n = ::send(io_, text.data(), text.size(), MSG_NOSIGNAL);
    if (n > 0) {
      text.erase(0, static_cast<size_t>(n));
    } else if (n == 0 || errno == EAGAIN) {
      return;
    } else if (errno != EINTR) {
      text.clear();  // it is gone: the end of its output tells
    }
  }
}

Answer Worker::Ask(const wire::Request& request,
                   const std::function<void(const std::string&)>& log,
                   const std::function<Asked()>& asked,
                   std::int64_t watchdog_ms,
                   const std::function<void(const MetricsSample&)>& sample) {
  auto say = [&](const std::string& line) {
    if (log) log(line);
  };
  Answer a;
  const os::Moment begin = os::Now();
  os::Moment term_at{};
  // Sent as it is read from: a worker that speaks first, or hangs, holds
  // neither the clock nor stop.
  std::string unsent = wire::ToJson(request) + "\n";
  bool open = true;
  while (open) {
    Send(unsent);
    const Asked now = asked ? asked() : Asked::kGoOn;
    if (now == Asked::kCutOff) {
      Kill();
      a.stopped = true;
      a.failure = kCutOffText;
      return a;
    }
    if (!a.stopped &&
        (now == Asked::kEnd ||
         (watchdog_ms > 0 && os::MsSince(begin) >= watchdog_ms))) {
      process_->Signal(SIGTERM);
      a.stopped = true;
      term_at = os::Now();
    }
    if (a.stopped && os::MsSince(term_at) >= kKillAfterTermMs) {
      Kill();
      a.failure = kHung;
      return a;
    }
    pollfd fds[2] = {{io_, POLLIN, 0}, {err_, POLLIN, 0}};
    if (!unsent.empty()) fds[0].events |= POLLOUT;
    poll(fds, 2, static_cast<int>(kPollSliceMs));
    said_.Read(err_);
    while (auto line = said_.Next()) say(*line);
    open = out_.Read(io_);
    while (!a.frame) {
      const auto line = out_.Next();
      if (!line) break;
      auto frame = wire::Frame::Of(*line);
      if (a.stopped && frame) term_at = os::Now();  // it does not hang
      if (frame && frame->kind() == wire::Frame::Kind::kLog) {
        say(frame->text());
      } else if (frame && frame->kind() == wire::Frame::Kind::kSample) {
        MetricsSample s;
        if (sample && frame->Read(s)) sample(s);
      } else if (frame) {
        a.stopped = a.stopped || frame->IsLast();
        a.frame = std::move(frame);
      } else {
        say(*line);
      }
    }
    if (a.frame) return a;
  }
  // Its output ended without an answer: it is gone or going. What it said last
  // is in its stderr.
  if (!process_->WaitExit(kKillAfterTermMs)) Kill();
  said_.Read(err_);
  while (auto line = said_.Next()) say(*line);
  if (const std::string last = said_.Rest(); !last.empty()) say(last);
  a.failure = a.stopped ? kHung : "the engine worker " + process_->ExitText();
  return a;
}

}  // namespace gps::engine::supervised
