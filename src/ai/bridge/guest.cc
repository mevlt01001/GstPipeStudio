// guest.cc – the other program's end. See bridge.h.
// SPDX-License-Identifier: MIT
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>

#include "ai/bridge/bridge.h"
#include "ai/bridge/messages.h"

namespace gps::ai {
namespace {

constexpr int kAnswerMs = 10'000;  // the window may be busy drawing

}  // namespace

std::optional<Answered> Guest::Say(const Ask& ask) const {
  const int fd = Connect(socket_, kAnswerMs);
  if (fd < 0) return std::nullopt;
  std::string heard;
  if (SendAll(fd, ToLine(ask))) {
    char part[65536];
    while (heard.find('\n') == std::string::npos) {
      const ssize_t n = ::recv(fd, part, sizeof part, 0);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;
      heard.append(part, static_cast<std::size_t>(n));
    }
  }
  ::close(fd);
  if (auto answered = AnsweredIn(heard)) return answered;
  return Refusal{Refusal::Kind::kNo, "the studio's window does not answer"};
}

}  // namespace gps::ai
