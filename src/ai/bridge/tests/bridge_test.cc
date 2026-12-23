// bridge_test.cc – the two ends of ai.bridge, over a real socket.
// SPDX-License-Identifier: MIT
#include "ai/bridge/bridge.h"

#include <sys/poll.h>
#include <sys/stat.h>

#include <atomic>
#include <cstdio>
#include <optional>
#include <string>
#include <thread>
#include <variant>

#include "os/files/files.h"
#include "testing/check.h"

namespace ai = gps::ai;
using ai::Ask;
using ai::Front;
using ai::Refusal;

namespace {

// Serves while it lives, as the window's event loop does.
class Loop {
 public:
  explicit Loop(ai::Host& host)
      : thread_([this, &host] {
          while (!stop_) {
            pollfd ready{host.fd(), POLLIN, 0};
            if (poll(&ready, 1, 20) > 0) host.Serve();
          }
        }) {}
  Loop(const Loop&) = delete;
  Loop& operator=(const Loop&) = delete;
  ~Loop() {
    stop_ = true;
    thread_.join();
  }

 private:
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

}  // namespace

int main() {
  const gps::os::TempFolder folder("gps-bridge");
  const std::string socket = folder.path() + "/state/window.sock";
  const ai::Guest guest(socket);

  std::puts("-- nobody there");
  GPS_CHECK(!guest.Say({Ask::What::kFront, "a"}));

  std::puts("-- each question and its answer, whole");
  Ask heard;
  ai::Answered next = Front{};
  ai::Host host(socket, [&](const Ask& ask) {
    heard = ask;
    return next;
  });
  GPS_CHECK(!host.Listen());
  struct stat file{};
  GPS_CHECK(stat(socket.c_str(), &file) == 0 && (file.st_mode & 0077) == 0);
  std::string big = "[element:a]\n\"ü\"\n";
  while (big.size() < 1'000'000) big += big;
  {
    const Loop loop(host);
    next = Front{"7-2", 41, "/x/a.conf", big, true};
    const auto front =
        guest.Say({Ask::What::kPut, "claude-code", "7-1", 40, big, "/y", true});
    GPS_CHECK(heard.what == Ask::What::kPut && heard.who == "claude-code" &&
              heard.id == "7-1" && heard.at == 40 && heard.text == big &&
              heard.path == "/y" && heard.overwrite);
    GPS_CHECK(front && std::holds_alternative<Front>(*front));
    if (front && std::holds_alternative<Front>(*front)) {
      const auto& f = std::get<Front>(*front);
      GPS_CHECK(f.id == "7-2" && f.at == 41 && f.path == "/x/a.conf" &&
                f.text == big && f.modified);
    }
    for (const auto kind :
         {Refusal::Kind::kNo, Refusal::Kind::kBusy, Refusal::Kind::kChanged}) {
      next = Refusal{kind, "because"};
      const auto no = guest.Say({Ask::What::kSave, "a"});
      const auto* refusal = no ? std::get_if<Refusal>(&*no) : nullptr;
      GPS_CHECK(refusal && refusal->kind == kind && refusal->why == "because");
    }

    std::puts("-- a second window: the first one keeps them");
    ai::Host second(socket, [](const Ask&) { return Front{}; });
    const auto why = second.Listen();
    GPS_CHECK(why && gps::testing::Contains(*why, "another window"));
  }
  GPS_CHECK(gps::os::Exists(socket));

  std::puts("-- closed, then open again");
  host.Close();
  GPS_CHECK(!guest.Say({Ask::What::kFront, "a"}) && host.fd() == -1);
  GPS_CHECK(!host.Listen());
  {
    const Loop loop(host);
    next = Front{"1", 1, "", "", false};
    GPS_CHECK(guest.Say({Ask::What::kFront, "a"}));
  }

  std::puts("-- a name no socket can have");
  ai::Host far(folder.path() + "/" + std::string(120, 'x'),
               [](const Ask&) { return Front{}; });
  GPS_CHECK(far.Listen());
  return gps::testing::Finish("bridge_test");
}
