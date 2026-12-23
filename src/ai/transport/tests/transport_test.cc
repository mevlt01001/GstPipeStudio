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
      ai::Serve(
          fd_[0], [this](const std::string& line) { Heard(line); },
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
    End();
    if (server_.joinable()) server_.join();
    ::close(fd_[0]);
  }
  void Say(const std::string& text) {
    GPS_CHECK(write(fd_[1], text.data(), text.size()) ==
              static_cast<ssize_t>(text.size()));
  }
  void Line(const std::string& text) { Say(text + "\n"); }
  void End() {  // of the input
    if (fd_[1] >= 0) ::close(fd_[1]);
    fd_[1] = -1;
  }
  bool Ended() {  // within two seconds
    for (int i = 0; i < 200 && !done_; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return done_;
  }
  // Everything heard so far, once there are n lines.
  std::vector<std::string> Lines(size_t n) {
    std::unique_lock<std::mutex> lock(mutex_);
    more_.wait_for(lock, std::chrono::seconds(2),
                   [&] { return lines_.size() >= n; });
    GPS_CHECK_EQ(lines_.size(), n);
    return lines_;
  }
  std::string Only() { return Only(1); }
  std::string Only(size_t n) {
    const auto all = Lines(n);
    return all.size() == n ? all.back() : "";
  }
  void Started(int n) {  // until n requests were begun
    for (int i = 0; i < 200 && begun_ < n; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    GPS_CHECK_EQ(begun_.load(), n);
  }
  std::atomic<bool> let_go{false}, told{false}, stop{false};

 private:
  void Heard(const std::string& line) {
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

std::string Error(const std::string& id, int code, const std::string& why) {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id +
         ",\"error\":{\"code\":" + std::to_string(code) + ",\"message\":\"" +
         why + "\"}}";
}
std::string Result(const std::string& id, const std::string& method,
                   const std::string& params = "{}") {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"method\":\"" +
         method + "\",\"params\":" + params + "}}";
}
std::string Ask(const std::string& id, const std::string& method) {
  return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"method\":\"" + method +
         "\"}";
}
std::string Cancel(const std::string& id) {
  return "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/"
         "cancelled\",\"params\":{\"requestId\":" +
         id + "}}";
}

void Framing() {
  std::puts("-- requests, in order; the id comes back as it was");
  Client c;
  c.Say(Ask("1", "a") + "\n\n  \r\n" + Ask("\"x-1\"", "b") +
        "\r\n{\"id\":2.50,\"method\":\"c\",\"par");  // cut anywhere
  c.Lines(2);
  c.Line("ams\":{\"n\":1.50}}");
  const auto got = c.Lines(3);
  GPS_CHECK(got ==
            (std::vector<std::string>{Result("1", "a"), Result("\"x-1\"", "b"),
                                      Result("2.50", "c", "{\"n\":1.50}")}));

  std::puts("-- what is no request");
  size_t n = 3;
  for (const char* bad : {"{", "x"}) {
    c.Line(bad);
    GPS_CHECK_EQ(c.Only(++n), Error("null", -32700, "Parse error"));
  }
  for (const char* bad :
       {"123", "\"a\"", "[{\"id\":1,\"method\":\"a\"}]", "{}", "{\"id\":1}",
        "{\"id\":1,\"method\":2}", "{\"id\":null,\"method\":\"a\"}",
        "{\"id\":[1],\"method\":\"a\"}", "{\"id\":true,\"method\":\"a\"}"}) {
    c.Line(bad);
    GPS_CHECK_EQ(c.Only(++n), Error("null", -32600, "Invalid request"));
  }
  c.Line("{\"id\":7,\"method\":\"a\",\"params\":[]}");
  GPS_CHECK_EQ(c.Only(++n), Error("7", -32602, "params must be an object"));
  c.Line(Ask("8", "fail"));
  GPS_CHECK_EQ(c.Only(++n), Error("8", -32601, "no such method"));
  for (const char* notification : {"{\"method\":\"notifications/initialized\"}",
                                   "{\"method\":\"a\",\"params\":3}"}) {
    c.Line(notification);
  }
  c.Line(Ask("10", "a"));  // they got no answer
  GPS_CHECK_EQ(c.Only(++n), Result("10", "a"));

  std::puts(
      "-- the input's end: a last line without a newline is answered too");
  c.Say(Ask("11", "a"));
  c.End();
  GPS_CHECK_EQ(c.Only(++n), Result("11", "a"));
  GPS_CHECK(c.Ended());
}

void Cancelling() {
  std::puts(
      "-- ping is answered while a request runs; cancelling finds its own "
      "request");
  Client c;
  c.Line(Ask("1", "slow"));
  c.Started(1);
  c.Line(Ask("2", "a"));
  c.Line(Ask("3", "b"));
  c.Line(Ask("\"2\"", "c"));
  c.Line(Ask("4", "ping"));
  GPS_CHECK_EQ(c.Only(),
               std::string("{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{}}"));
  c.Line(Cancel("2"));   // waiting: never begun; "2" is another one
  c.Line(Cancel("99"));  // nobody's
  c.Line("{\"method\":\"notifications/cancelled\"}");
  c.Line(Ask("5", "ping"));
  c.Lines(2);
  GPS_CHECK(!c.told);
  c.Line(Cancel("1"));  // running: told to stop, no answer
  const auto got = c.Lines(4);
  GPS_CHECK(c.told && got[2] == Result("3", "b") &&
            got[3] == Result("\"2\"", "c"));
  c.Started(3);

  std::puts("-- initialize cannot be cancelled");
  Client d;
  d.Line(Ask("0", "slow"));
  d.Started(1);
  d.Line(Ask("1", "initialize"));
  d.Line(Cancel("1"));
  d.Line(Ask("2", "ping"));
  d.Lines(1);
  d.let_go = true;
  GPS_CHECK_EQ(d.Only(3), Result("1", "initialize"));
}

void Ending() {
  std::puts(
      "-- the input ends while a request runs: everything asked is still "
      "answered");
  {
    Client c;
    c.Line(Ask("1", "slow"));
    c.Line(Ask("2", "a"));
    c.Started(1);
    c.End();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    c.let_go = true;
    GPS_CHECK(c.Lines(2) == (std::vector<std::string>{Result("1", "slow"),
                                                      Result("2", "a")}));
    GPS_CHECK(c.Ended());
  }
  std::puts(
      "-- stop, with the input still open: the running one is told, the "
      "waiting one is dropped");
  {
    Client c;
    c.Line(Ask("1", "slow"));
    c.Line(Ask("2", "a"));
    c.Started(1);
    c.stop = true;
    GPS_CHECK(c.Ended() && c.told);
    c.Started(1);
  }
  std::puts("-- stop, with nothing to do");
  Client c;
  c.stop = true;
  GPS_CHECK(c.Ended());
}

}  // namespace

int main() {
  Framing();
  Cancelling();
  Ending();
  return testing::Finish("transport_test");
}
