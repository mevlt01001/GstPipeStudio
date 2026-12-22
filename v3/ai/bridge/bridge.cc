// bridge.cc – what both ends share. See messages.h.
// SPDX-License-Identifier: MIT
#include "ai/bridge/bridge.h"

#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "ai/bridge/messages.h"
#include "json/json.h"

namespace gps::ai {
namespace {

constexpr std::array<std::pair<Ask::What, const char*>, 5> kWhats{{
    {Ask::What::kFront, "front"},
    {Ask::What::kPut, "put"},
    {Ask::What::kOpen, "open"},
    {Ask::What::kSave, "save"},
    {Ask::What::kReread, "reread"},
}};
constexpr std::array<std::pair<Refusal::Kind, const char*>, 3> kKinds{{
    {Refusal::Kind::kNo, "no"},
    {Refusal::Kind::kBusy, "busy"},
    {Refusal::Kind::kChanged, "changed"},
}};

template <typename Table, typename Key>
const char* NameIn(const Table& table, Key key) {
  for (const auto& [each, name] : table) {
    if (each == key) return name;
  }
  return "";
}

std::string Text(const json::Value& from, const char* key) {
  const json::Value* v = from.Find(key);
  return v && v->type == json::Value::Type::kString ? v->text : "";
}

bool Flag(const json::Value& from, const char* key) {
  const json::Value* v = from.Find(key);
  return v && v->boolean;
}

std::int64_t Whole(const json::Value& from, const char* key) {
  const json::Value* v = from.Find(key);
  return v ? static_cast<std::int64_t>(v->number) : 0;
}

std::optional<json::Value> ObjectIn(const std::string& line) {
  auto said = json::Parse(line);
  if (!said || said->type != json::Value::Type::kObject) return std::nullopt;
  return said;
}

}  // namespace

std::string ToLine(const Ask& ask) {
  json::Writer w;
  return w.BeginObject()
             .Key("ask")
             .String(NameIn(kWhats, ask.what))
             .Key("who")
             .String(ask.who)
             .Key("id")
             .String(ask.id)
             .Key("at")
             .Integer(ask.at)
             .Key("text")
             .String(ask.text)
             .Key("path")
             .String(ask.path)
             .Key("overwrite")
             .Boolean(ask.overwrite)
             .End()
             .str() +
         "\n";
}

std::string ToLine(const Answered& answered) {
  json::Writer w;
  w.BeginObject();
  if (const auto* no = std::get_if<Refusal>(&answered)) {
    w.Key("no").String(NameIn(kKinds, no->kind)).Key("why").String(no->why);
  } else {
    const auto& front = std::get<Front>(answered);
    w.Key("id")
        .String(front.id)
        .Key("at")
        .Integer(front.at)
        .Key("path")
        .String(front.path)
        .Key("text")
        .String(front.text)
        .Key("modified")
        .Boolean(front.modified);
  }
  return w.End().str() + "\n";
}

std::optional<Ask> AskIn(const std::string& line) {
  const auto said = ObjectIn(line);
  if (!said) return std::nullopt;
  for (const auto& [what, name] : kWhats) {
    if (Text(*said, "ask") != name) continue;
    return Ask{what,
               Text(*said, "who"),
               Text(*said, "id"),
               Whole(*said, "at"),
               Text(*said, "text"),
               Text(*said, "path"),
               Flag(*said, "overwrite")};
  }
  return std::nullopt;
}

std::optional<Answered> AnsweredIn(const std::string& line) {
  const auto said = ObjectIn(line);
  if (!said) return std::nullopt;
  for (const auto& [kind, name] : kKinds) {
    if (Text(*said, "no") == name) return Refusal{kind, Text(*said, "why")};
  }
  return Front{Text(*said, "id"), Whole(*said, "at"), Text(*said, "path"),
               Text(*said, "text"), Flag(*said, "modified")};
}

std::optional<sockaddr_un> AddressOf(const std::string& socket) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (socket.size() >= sizeof address.sun_path) return std::nullopt;
  socket.copy(address.sun_path, socket.size());
  return address;
}

int Connect(const std::string& socket, int ms) {
  const auto address = AddressOf(socket);
  if (!address) return -1;
  const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  const timeval wait{ms / 1000, static_cast<suseconds_t>(ms % 1000) * 1000};
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&*address),
                sizeof *address) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

bool SendAll(int fd, const std::string& bytes) {
  for (std::size_t sent = 0; sent < bytes.size();) {
    const ssize_t n =
        ::send(fd, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    sent += static_cast<std::size_t>(n);
  }
  return true;
}

}  // namespace gps::ai
