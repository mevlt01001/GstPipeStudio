// transport.cpp – see transport.h.
#include "ai/transport/transport.h"

#include <poll.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace gps::ai {
namespace {

constexpr int kLookMs = 50;  // how often the reader looks whether it must stop

// JSON-RPC 2.0's errors.
constexpr int kBadJson = -32700, kBadRequest = -32600, kBadParams = -32602, kInternal = -32603;

using Type = json::Value::Type;

std::string message(const json::Value& id, const Reply& reply) {
    json::Writer w;
    w.beginObject().key("jsonrpc").string("2.0").key("id").value(id);
    if (reply.code == 0) w.key("result").raw(reply.result);
    else w.key("error").beginObject().key("code").integer(reply.code).key("message").string(reply.why).end();
    return w.end().str();
}

class Conversation {
public:
    Conversation(const std::function<void(const std::string&)>& out, const Handler& handler, const std::function<bool()>& stop)
        : out_(out), handler_(handler), stop_(stop) {}

    // The reading thread's.
    void take(const std::string& line);
    void close();  // nothing more comes

    // The answering thread's: until it is closed and nothing waits, or stop().
    void answerAll();

private:
    struct Job {
        json::Value id;
        Request request;
        std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
        bool is(const json::Value& other) const {
            return id.type == other.type && id.text == other.text && request.method != "initialize";  // that one cannot be cancelled
        }
    };

    void cancel(const json::Value& id);
    void say(const json::Value& id, const Reply& reply) {
        std::lock_guard<std::mutex> lock(outMutex_);
        out_(message(id, reply));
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

void Conversation::take(const std::string& line) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) return;
    const json::Value none;
    const auto said = json::parse(line);
    if (!said) return say(none, {"", kBadJson, "Parse error"});
    const json::Value* method = said->find("method");
    const json::Value* id = said->find("id");
    if (!method || method->type != Type::String || (id && id->type != Type::String && id->type != Type::Number))
        return say(none, {"", kBadRequest, "Invalid request"});
    const json::Value* params = said->find("params");
    if (params && params->type != Type::Object) {
        if (id) say(*id, {"", kBadParams, "params must be an object"});
        return;
    }
    if (!id) {  // a notification
        const json::Value* about = params && method->text == "notifications/cancelled" ? params->find("requestId") : nullptr;
        if (about) cancel(*about);
        return;
    }
    if (method->text == "ping") return say(*id, {"{}", 0, ""});

    Job job;
    job.id = *id;
    job.request.method = method->text;
    job.request.params.type = Type::Object;
    if (params) job.request.params = *params;
    job.request.line = line;
    std::lock_guard<std::mutex> lock(mutex_);
    waiting_.push_back(std::move(job));
    more_.notify_one();
}

void Conversation::cancel(const json::Value& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_ && running_->is(id)) *running_->cancelled = true;
    for (auto job = waiting_.begin(); job != waiting_.end();) job = job->is(id) ? waiting_.erase(job) : job + 1;
}

void Conversation::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_ = true;
    more_.notify_one();
}

void Conversation::answerAll() {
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
        Reply reply;
        try {
            reply = handler_(job.request, [&] { return *job.cancelled || stop_(); });
        } catch (const std::exception& e) {
            reply = {"", kInternal, e.what()};
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            running_.reset();
        }
        if (!*job.cancelled) say(job.id, reply);
    }
}

}  // namespace

void serve(int in, const std::function<void(const std::string&)>& out, const Handler& handler, const std::function<bool()>& stop) {
    Conversation conversation(out, handler, stop);
    std::thread answering([&] { conversation.answerAll(); });

    std::string text;
    while (!stop()) {
        pollfd ready{in, POLLIN, 0};  // the file stays blocking: other processes have it too
        if (poll(&ready, 1, kLookMs) <= 0) continue;
        char part[65536];
        const ssize_t n = ::read(in, part, sizeof part);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            conversation.take(text);  // a last line without its newline
            break;
        }
        size_t from = text.size();
        text.append(part, static_cast<size_t>(n));
        size_t start = 0;
        for (size_t end; (end = text.find('\n', from)) != std::string::npos; start = from = end + 1) conversation.take(text.substr(start, end - start));
        text.erase(0, start);
    }
    conversation.close();
    answering.join();
}

}  // namespace gps::ai
