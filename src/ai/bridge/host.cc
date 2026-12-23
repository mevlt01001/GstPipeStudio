// host.cc – the window's end. See bridge.h.
// SPDX-License-Identifier: MIT
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <optional>
#include <string>

#include "ai/bridge/bridge.h"
#include "ai/bridge/messages.h"
#include "os/files/files.h"

namespace gps::ai {
namespace {

constexpr int kPeers = 8;     // that wait to be let in
constexpr int kSendMs = 500;  // the window is not held up longer
constexpr int kLookMs = 200;  // for another window
constexpr std::size_t kMost = std::size_t{16} << 20;  // bytes of one line

void Watch(int poll, int fd) {
  epoll_event event{};
  event.events = EPOLLIN;
  event.data.fd = fd;
  epoll_ctl(poll, EPOLL_CTL_ADD, fd, &event);
}

}  // namespace

std::optional<std::string> Host::Listen() {
  if (poll_ >= 0) return std::nullopt;
  const auto address = AddressOf(socket_);
  if (!address) return "the name is too long for a socket: " + socket_;
  if (auto why = os::MakeFolder(os::FolderOf(socket_))) return why;
  if (const int other = Connect(socket_, kLookMs); other >= 0) {
    ::close(other);
    return "they work with another window of the studio";
  }
  ::unlink(socket_.c_str());  // of one that ended without a word
  listen_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  const mode_t before = ::umask(S_IRWXG | S_IRWXO);  // the user's alone
  const bool bound =
      listen_ >= 0 &&
      ::bind(listen_, reinterpret_cast<const sockaddr*>(&*address),
             sizeof *address) == 0 &&
      ::listen(listen_, kPeers) == 0;
  const std::string why = std::strerror(errno);
  ::umask(before);
  if (!bound) {
    if (listen_ >= 0) ::close(listen_);
    listen_ = -1;
    return socket_ + ": " + why;
  }
  poll_ = epoll_create1(EPOLL_CLOEXEC);
  Watch(poll_, listen_);
  return std::nullopt;
}

void Host::Close() {
  if (poll_ < 0) return;
  for (const auto& [peer, line] : peers_) ::close(peer);
  peers_.clear();
  ::unlink(socket_.c_str());
  ::close(listen_);
  ::close(poll_);
  listen_ = poll_ = -1;
}

void Host::Serve() {
  std::array<epoll_event, kPeers + 1> events{};
  const int count = poll_ < 0 ? 0
                              : epoll_wait(poll_, events.data(),
                                           static_cast<int>(events.size()), 0);
  for (int i = 0; i < count && poll_ >= 0; ++i) {
    const int fd = events[static_cast<std::size_t>(i)].data.fd;
    if (fd == listen_) {
      Accept();
    } else if (peers_.contains(fd) && !Hear(fd)) {
      Drop(fd);
    }
  }
}

void Host::Accept() {
  const int peer = ::accept4(listen_, nullptr, nullptr, SOCK_CLOEXEC);
  if (peer < 0) return;
  ucred who{};
  socklen_t size = sizeof who;
  if (::getsockopt(peer, SOL_SOCKET, SO_PEERCRED, &who, &size) != 0 ||
      who.uid != ::geteuid()) {
    ::close(peer);
    return;
  }
  const timeval wait{0, kSendMs * 1000};
  ::setsockopt(peer, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
  peers_[peer];
  Watch(poll_, peer);
}

bool Host::Hear(int peer) {
  char part[65536];
  const ssize_t n = ::recv(peer, part, sizeof part, MSG_DONTWAIT);
  if (n < 0) return errno == EAGAIN || errno == EINTR;
  if (n == 0) return false;
  std::string& line = peers_[peer];
  line.append(part, static_cast<std::size_t>(n));
  const std::size_t end = line.find('\n');
  if (end == std::string::npos) return line.size() < kMost;
  const auto ask = AskIn(line.substr(0, end));
  line.erase(0, end + 1);
  // answer_ may run an event loop and end up in Close(): peer is looked for
  // again.
  const Answered answered =
      ask ? answer_(*ask)
          : Answered{Refusal{Refusal::Kind::kNo, "that is no question"}};
  return peers_.contains(peer) && SendAll(peer, ToLine(answered));
}

void Host::Drop(int peer) {
  if (peers_.erase(peer) > 0) ::close(peer);  // epoll forgets it with that
}

}  // namespace gps::ai
