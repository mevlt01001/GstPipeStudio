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
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "engine/api/api.h"
#include "os/process/process.h"
#include "wire/wire.h"

namespace gps::engine::supervised {
namespace {

using Clock = std::chrono::steady_clock;

std::int64_t MsSince(Clock::time_point t) {
  return static_cast<std::int64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t)
          .count());
}

const char* const kHung = "the engine worker stopped answering and was ended";

}  // namespace

std::variant<std::unique_ptr<Worker>, std::string> Worker::start(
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
  auto started = os::Process::start({{path}, env, io[1], io[1], err[1]});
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
    process_->signal(SIGTERM);
    if (!process_->WaitExit(kKillAfterTermMs)) kill();
  }
  close(err_);
}

void Worker::kill() {
  process_->signal(SIGKILL);
  process_->WaitExit(-1);
}

bool Worker::alive() { return !process_->WaitExit(0); }

bool Worker::send(const std::string& text) {
  for (size_t done = 0; done < text.size();) {
    const ssize_t n =
        ::send(io_, text.data() + done, text.size() - done, MSG_NOSIGNAL);
    if (n > 0) {
      done += static_cast<size_t>(n);
    } else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
      pollfd out{io_, POLLOUT, 0};
      poll(&out, 1, static_cast<int>(kPollSliceMs));
    } else {
      return false;
    }
  }
  return true;
}

Answer Worker::ask(const wire::Request& request,
                   const std::function<void(const std::string&)>& log,
                   const std::function<bool()>& stop, std::int64_t watchdog_ms,
                   const std::function<void(const MetricsSample&)>& sample) {
  auto say = [&](const std::string& line) {
    if (log) log(line);
  };
  Answer a;
  const Clock::time_point begin = Clock::now();
  Clock::time_point term_at{};
  bool open = send(wire::ToJson(request) + "\n");
  while (open) {
    if (!a.stopped && ((stop && stop()) ||
                       (watchdog_ms > 0 && MsSince(begin) >= watchdog_ms))) {
      process_->signal(SIGTERM);
      a.stopped = true;
      term_at = Clock::now();
    }
    if (a.stopped && MsSince(term_at) >= kKillAfterTermMs) {
      kill();
      a.failure = kHung;
      return a;
    }
    pollfd fds[2] = {{io_, POLLIN, 0}, {err_, POLLIN, 0}};
    poll(fds, 2, static_cast<int>(kPollSliceMs));
    said_.read(err_);
    while (auto line = said_.next()) say(*line);
    open = out_.read(io_);
    while (!a.frame) {
      const auto line = out_.next();
      if (!line) break;
      auto frame = wire::Frame::of(*line);
      if (frame && frame->kind() == wire::Frame::Kind::kLog) {
        say(frame->text());
      } else if (frame && frame->kind() == wire::Frame::Kind::kSample) {
        MetricsSample s;
        if (sample && frame->read(s)) sample(s);
      } else if (frame) {
        a.frame = std::move(frame);
      } else {
        say(*line);
      }
    }
    if (a.frame) return a;
  }
  // Its output ended without an answer: it is gone or going. What it said last
  // is in its stderr.
  if (!process_->WaitExit(kKillAfterTermMs)) kill();
  said_.read(err_);
  while (auto line = said_.next()) say(*line);
  if (const std::string last = said_.rest(); !last.empty()) say(last);
  a.failure = a.stopped ? kHung : "the engine worker " + process_->ExitText();
  return a;
}

}  // namespace gps::engine::supervised
