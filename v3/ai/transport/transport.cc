// transport.cc – see transport.h.
// SPDX-License-Identifier: MIT
#include "ai/transport/transport.h"

#include <sys/poll.h>
#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "json/json.h"

namespace gps::ai {
namespace {

constexpr int kLookMs = 50;  // how often the reader looks whether it must stop

// JSON-RPC 2.0's errors.
constexpr int kBadJson = -32700, kBadRequest = -32600, kBadParams = -32602;

using Type = json::Value::Type;

std::string Message(const json::Value& id, const Reply& reply) {
  json::Writer w;
  w.BeginObject().Key("jsonrpc").String("2.0").Key("id").value(id);
  if (reply.code == 0) {
    w.Key("result").Raw(reply.result);
  } else {
    w.Key("error")
        .BeginObject()
        .Key("code")
        .Integer(reply.code)
        .Key("message")
        .String(reply.why)
        .End();
  }
  return w.End().str();
}

class Conversation {
 public:
  Conversation(const std::function<void(const std::string&)>& out,
               const Handler& handler, const std::function<bool()>& stop)
      : out_(out), handler_(handler), stop_(stop) {}

  // The reading thread's.
  void Take(const std::string& line);
  void Close();  // nothing more comes

  // The answering thread's: until it is closed and nothing waits, or stop().
  void AnswerAll();

 private:
  struct Job {
    json::Value id;
    Request request;
    std::shared_ptr<std::atomic<bool>> cancelled =
        std::make_shared<std::atomic<bool>>(false);
    bool Is(const json::Value& other) const {
      return id.type == other.type && id.text == other.text &&
             request.method != "initialize";  // that one cannot be cancelled
    }
  };

  void Cancel(const json::Value& id);
  void Say(const json::Value& id, const Reply& reply) {
    std::lock_guard<std::mutex> lock(outMutex_);
    out_(Message(id, reply));
  }

  const std::function<void(const std::string&)>& out_;
  const Handler& handler_;
  const std::function<bool()>& stop_;
  std::mutex outMutex_;

  std::mutex mutex_;  // of what follows
  std::condition_variable more_;
  std::deque<Job> waiting_;
  std::optional<Job> running_;
  bool closed_ = false;
};

void Conversation::Take(const std::string& line) {
  if (line.find_first_not_of(" \t\r") == std::string::npos) return;
  const json::Value none;
  const auto said = json::Parse(line);
  if (!said) return Say(none, {"", kBadJson, "Parse error"});
  const json::Value* method = said->Find("method");
  const json::Value* id = said->Find("id");
  if (!method || method->type != Type::kString ||
      (id && id->type != Type::kString && id->type != Type::kNumber)) {
    return Say(none, {"", kBadRequest, "Invalid request"});
  }
  const json::Value* params = said->Find("params");
  if (params && params->type != Type::kObject) {
    if (id) Say(*id, {"", kBadParams, "params must be an object"});
    return;
  }
  if (!id) {  // a notification
    const json::Value* about =
        params && method->text == "notifications/cancelled"
            ? params->Find("requestId")
            : nullptr;
    if (about) Cancel(*about);
    return;
  }
  if (method->text == "ping") return Say(*id, {"{}", 0, ""});

  Job job;
  job.id = *id;
  job.request.method = method->text;
  job.request.params.type = Type::kObject;
  if (params) job.request.params = *params;
  job.request.line = line;
  std::lock_guard<std::mutex> lock(mutex_);
  waiting_.push_back(std::move(job));
  more_.notify_one();
}

void Conversation::Cancel(const json::Value& id) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_ && running_->Is(id)) *running_->cancelled = true;
  for (auto job = waiting_.begin(); job != waiting_.end();) {
    job = job->Is(id) ? waiting_.erase(job) : job + 1;
  }
}

void Conversation::Close() {
  std::lock_guard<std::mutex> lock(mutex_);
  closed_ = true;
  more_.notify_one();
}

void Conversation::AnswerAll() {
  for (;;) {
    Job job;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      more_.wait(lock, [&] { return closed_ || !waiting_.empty(); });
      if (waiting_.empty() || stop_()) return;
      job = std::move(waiting_.front());
      waiting_.pop_front();
      running_ = job;
    }
    const Reply reply =
        handler_(job.request, [&] { return *job.cancelled || stop_(); });
    {
      std::lock_guard<std::mutex> lock(mutex_);
      running_.reset();
    }
    if (!*job.cancelled) Say(job.id, reply);
  }
}

}  // namespace

void Serve(int in, const std::function<void(const std::string&)>& out,
           const Handler& handler, const std::function<bool()>& stop) {
  Conversation conversation(out, handler, stop);
  std::thread answering([&] { conversation.AnswerAll(); });

  std::string text;
  while (!stop()) {
    pollfd ready{in, POLLIN,
                 0};  // the file stays blocking: other processes have it too
    if (poll(&ready, 1, kLookMs) <= 0) continue;
    char part[65536];
    const ssize_t n = ::read(in, part, sizeof part);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) {
      conversation.Take(text);  // a last line without its newline
      break;
    }
    size_t from = text.size();
    text.append(part, static_cast<size_t>(n));
    size_t start = 0;
    for (size_t end; (end = text.find('\n', from)) != std::string::npos;
         start = from = end + 1) {
      conversation.Take(text.substr(start, end - start));
    }
    text.erase(0, start);
  }
  conversation.Close();
  answering.join();
}

}  // namespace gps::ai
