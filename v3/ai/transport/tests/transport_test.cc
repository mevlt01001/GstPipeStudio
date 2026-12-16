// transport_test.cc – a conversation over a pipe: order, errors, cancelling,
// the end.
// SPDX-License-Identifier: MIT
#include "ai/transport/transport.h"

#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "testing/check.h"

namespace ai = gps::ai;
namespace json = gps::json;
namespace testing = gps::testing;
using ai::Reply;
using ai::Request;

namespace {

// A client: "slow" requests wait until it lets go or they are told to stop.
class Client {
 public:
  Client() {
    GPS_CHECK(pipe(fd_) == 0);
    server_ = std::thread([this] {
      ai::serve(
          fd_[0], [this](const std::string& line) { heard(line); },
          [this](const Request& r, const std::function<bool()>& stop) {
            return answer(r, stop);
          },
          [this] { return stop.load(); });
      done_ = true;
    });
  }
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  ~Client() {
    stop = true;
    end();
    if (server_.joinable()) server_.join();
    ::close(fd_[0]);
  }
  void say(const std::string& text) {
    GPS_CHECK(write(fd_[1], text.data(), text.size()) ==
              static_cast<ssize_t>(text.size()));
  }
  void line(const std::string& text) { say(text + "\n"); }
  void end() {  // of the input
    if (fd_[1] >= 0) ::close(fd_[1]);
    fd_[1] = -1;
  }
  bool ended() {  // within two seconds
    for (int i = 0; i < 200 && !done_; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return done_;
  }
  // Everything heard so far, once there are n lines.
  std::vector<std::string> lines(size_t n) {
    std::unique_lock<std::mutex> lock(mutex_);
    more_.wait_for(lock, std::chrono::seconds(2),
                   [&] { return lines_.size() >= n; });
    GPS_CHECK_EQ(lines_.size(), n);
    return lines_;
  }
  std::string only() { return only(1); }
  std::string only(size_t n) {
    const auto all = lines(n);
    return all.size() == n ? all.back() : "";
  }
  void started(int n) {  // until n requests were begun
    for (int i = 0; i < 200 && begun_ < n; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    GPS_CHECK_EQ(begun_.load(), n);
  }
  std::atomic<bool> let_go{false}, told{false}, stop{false};

 private:
  void heard(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    lines_.push_back(line);
    more_.notify_all();
  }
  Reply answer(const Request& r, const std::function<bool()>& stop) {
    ++begun_;
    if (r.method == "fail") return {"", -32601, "no such method"};
    while (r.method == "slow" && !let_go) {
      if (stop()) {
        told = true;
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return {"{\"method\":\"" + r.method +
                "\",\"params\":" + json::Writer().value(r.params).str() + "}",
            0, ""};
  }

  int fd_[2] = {-1, -1};
  std::thread server_;
  std::atomic<bool> done_{false};
  std::atomic<int> begun_{0};
  std::mutex mutex_;
  std::condition_variable more_;
  std::vector<std::string> lines_;
};

std::string error(const std::string& id, int code, const std::string& why) {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id +
         ",\"error\":{\"code\":" + std::to_string(code) + ",\"message\":\"" +
         why + "\"}}";
}
std::string result(const std::string& id, const std::string& method,
                   const std::string& params = "{}") {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"method\":\"" +
         method + "\",\"params\":" + params + "}}";
}
std::string ask(const std::string& id, const std::string& method) {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"method\":\"" + method +
         "\"}";
}
std::string cancel(const std::string& id) {
  return "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/"
         "cancelled\",\"params\":{\"requestId\":" +
         id + "}}";
}

void framing() {
  std::puts("-- requests, in order; the id comes back as it was");
  Client c;
  c.say(ask("1", "a") + "\n\n  \r\n" + ask("\"x-1\"", "b") +
        "\r\n{\"id\":2.50,\"method\":\"c\",\"par");  // cut anywhere
  c.lines(2);
  c.line("ams\":{\"n\":1.50}}");
  const auto got = c.lines(3);
  GPS_CHECK(got ==
            (std::vector<std::string>{result("1", "a"), result("\"x-1\"", "b"),
                                      result("2.50", "c", "{\"n\":1.50}")}));

  std::puts("-- what is no request");
  size_t n = 3;
  for (const char* bad : {"{", "x"}) {
    c.line(bad);
    GPS_CHECK_EQ(c.only(++n), error("null", -32700, "Parse error"));
  }
  for (const char* bad :
       {"123", "\"a\"", "[{\"id\":1,\"method\":\"a\"}]", "{}", "{\"id\":1}",
        "{\"id\":1,\"method\":2}", "{\"id\":null,\"method\":\"a\"}",
        "{\"id\":[1],\"method\":\"a\"}", "{\"id\":true,\"method\":\"a\"}"}) {
    c.line(bad);
    GPS_CHECK_EQ(c.only(++n), error("null", -32600, "Invalid request"));
  }
  c.line("{\"id\":7,\"method\":\"a\",\"params\":[]}");
  GPS_CHECK_EQ(c.only(++n), error("7", -32602, "params must be an object"));
  c.line(ask("8", "fail"));
  GPS_CHECK_EQ(c.only(++n), error("8", -32601, "no such method"));
  for (const char* notification : {"{\"method\":\"notifications/initialized\"}",
                                   "{\"method\":\"a\",\"params\":3}"}) {
    c.line(notification);
  }
  c.line(ask("10", "a"));  // they got no answer
  GPS_CHECK_EQ(c.only(++n), result("10", "a"));

  std::puts(
      "-- the input's end: a last line without a newline is answered too");
  c.say(ask("11", "a"));
  c.end();
  GPS_CHECK_EQ(c.only(++n), result("11", "a"));
  GPS_CHECK(c.ended());
}

void cancelling() {
  std::puts(
      "-- ping is answered while a request runs; cancelling finds its own "
      "request");
  Client c;
  c.line(ask("1", "slow"));
  c.started(1);
  c.line(ask("2", "a"));
  c.line(ask("3", "b"));
  c.line(ask("\"2\"", "c"));
  c.line(ask("4", "ping"));
  GPS_CHECK_EQ(c.only(),
               std::string("{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{}}"));
  c.line(cancel("2"));   // waiting: never begun; "2" is another one
  c.line(cancel("99"));  // nobody's
  c.line("{\"method\":\"notifications/cancelled\"}");
  c.line(ask("5", "ping"));
  c.lines(2);
  GPS_CHECK(!c.told);
  c.line(cancel("1"));  // running: told to stop, no answer
  const auto got = c.lines(4);
  GPS_CHECK(c.told && got[2] == result("3", "b") &&
            got[3] == result("\"2\"", "c"));
  c.started(3);

  std::puts("-- initialize cannot be cancelled");
  Client d;
  d.line(ask("0", "slow"));
  d.started(1);
  d.line(ask("1", "initialize"));
  d.line(cancel("1"));
  d.line(ask("2", "ping"));
  d.lines(1);
  d.let_go = true;
  GPS_CHECK_EQ(d.only(3), result("1", "initialize"));
}

void ending() {
  std::puts(
      "-- the input ends while a request runs: everything asked is still "
      "answered");
  {
    Client c;
    c.line(ask("1", "slow"));
    c.line(ask("2", "a"));
    c.started(1);
    c.end();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    c.let_go = true;
    GPS_CHECK(c.lines(2) == (std::vector<std::string>{result("1", "slow"),
                                                      result("2", "a")}));
    GPS_CHECK(c.ended());
  }
  std::puts(
      "-- stop, with the input still open: the running one is told, the "
      "waiting one is dropped");
  {
    Client c;
    c.line(ask("1", "slow"));
    c.line(ask("2", "a"));
    c.started(1);
    c.stop = true;
    GPS_CHECK(c.ended() && c.told);
    c.started(1);
  }
  std::puts("-- stop, with nothing to do");
  Client c;
  c.stop = true;
  GPS_CHECK(c.ended());
}

}  // namespace

int main() {
  framing();
  cancelling();
  ending();
  return testing::finish("transport_test");
}
