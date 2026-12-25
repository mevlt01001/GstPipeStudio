// audit.cc – see audit.h.
// SPDX-License-Identifier: MIT
#include "ai/audit/audit.h"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "json/json.h"
#include "os/files/files.h"

namespace gps::ai {
namespace {

// "2026-12-10T17:04:05.123Z"
std::string Now() {
  timespec t{};
  clock_gettime(CLOCK_REALTIME, &t);
  tm utc{};
  gmtime_r(&t.tv_sec, &utc);
  char text[40], out[64];
  strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%S", &utc);
  std::snprintf(out, sizeof out, "%s.%03ldZ", text, t.tv_nsec / 1'000'000);
  return out;
}

// The other way; 0 when it is no such time.
std::int64_t SecondsOf(const std::string& written) {
  tm utc{};
  if (strptime(written.c_str(), "%Y-%m-%dT%H:%M:%S", &utc) == nullptr) return 0;
  return timegm(&utc);
}

// The last `size` bytes of a file.
std::string Tail(int fd, off_t length, off_t size) {
  std::string out(static_cast<size_t>(std::min(length, size)), '\0');
  const ssize_t n = pread(fd, out.data(), out.size(),
                          length - static_cast<off_t>(out.size()));
  out.resize(n > 0 ? static_cast<size_t>(n) : 0);
  return out;
}

// The number of the last whole line; 0 when there is none.
std::int64_t LastNumber(int fd, off_t length) {
  for (off_t size = 65536;; size *= 4) {
    const std::string text = Tail(fd, length, size);
    for (size_t end = text.rfind('\n'); end != std::string::npos && end > 0;
         end = text.rfind('\n', end - 1)) {
      const size_t before = text.rfind('\n', end - 1);
      if (before == std::string::npos && size < length) {
        break;  // its beginning is further back
      }
      const size_t start = before == std::string::npos ? 0 : before + 1;
      const auto line = json::Parse(text.substr(start, end - start));
      const json::Value* number = line ? line->Find("seq") : nullptr;
      if (number) return static_cast<std::int64_t>(number->number);
    }
    if (size >= length) return 0;
  }
}

std::string TextIn(const std::optional<json::Value>& entry, const char* key) {
  const json::Value* v = entry ? entry->Find(key) : nullptr;
  std::string out = v ? v->text : "";
  // A client's words: nothing in them steers the terminal they are shown in.
  std::ranges::replace_if(
      out, [](unsigned char c) { return c < ' ' || c == 0x7F; }, ' ');
  return out;
}

std::optional<Visit> VisitOf(const std::string& line) {
  const auto entry = json::Parse(line);
  if (!entry || TextIn(entry, "timestamp").empty()) return std::nullopt;
  return Visit{SecondsOf(TextIn(entry, "timestamp")),
               TextIn(entry, "clientName")};
}

// nullopt: a line in which nothing was done, or that cannot be read.
std::optional<Done> DoneOf(const std::string& line) {
  // Most lines are long and tell of nothing; they are not taken apart.
  if (line.find("\"told\":\"") == std::string::npos ||
      line.find("\"told\":\"\"}") != std::string::npos) {
    return std::nullopt;
  }
  const auto entry = json::Parse(line);
  const auto text = [&](const char* key) { return TextIn(entry, key); };
  const json::Value* ok = entry ? entry->Find("ok") : nullptr;
  if (text("told").empty()) return std::nullopt;
  return Done{SecondsOf(text("timestamp")), text("clientName"), text("told"),
              ok && ok->boolean, text("mode") == "window"};
}

// Closes the file, and with it lets go of the lock.
struct File {
  explicit File(int opened) : fd(opened) {}
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  ~File() {
    if (fd >= 0) ::close(fd);
  }
  int fd;
};

std::string FileIn(const std::string& folder) {
  return folder + "/mcp_audit.jsonl";
}

// The last things read() makes of the lines, the newest first.
template <class Thing>
std::vector<Thing> Newest(const std::string& folder, size_t most,
                          std::optional<Thing> (*read)(const std::string&)) {
  std::vector<Thing> out;
  const File file{::open(FileIn(folder).c_str(), O_RDONLY | O_CLOEXEC)};
  struct stat st{};
  if (file.fd < 0 || fstat(file.fd, &st) != 0) return out;
  for (off_t size = 1 << 20;; size *= 4) {  // answers can be long
    out.clear();
    const std::string text = Tail(file.fd, st.st_size, size);
    size_t end = text.size();
    while (end > 0 && out.size() < most) {
      const size_t before = text.rfind('\n', end - 1);
      if (before == std::string::npos && size < st.st_size) break;
      const size_t start = before == std::string::npos ? 0 : before + 1;
      if (auto thing = read(text.substr(start, end - start))) {
        out.push_back(*std::move(thing));
      }
      end = start == 0 ? 0 : start - 1;
    }
    if (out.size() == most || size >= st.st_size) return out;
  }
}

}  // namespace

std::optional<std::string> AuditLog::Record(const Entry& entry) {
  const std::string path = FileIn(folder_);
  auto failed = [&] {
    return "cannot write " + path + ": " + std::strerror(errno);
  };
  if (auto why = os::MakeFolder(folder_)) return why;
  const File file{
      ::open(path.c_str(), O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, 0600)};
  if (file.fd < 0) return failed();
  fchmod(file.fd, 0600);  // an older one anybody could read: what is asked may
                          // hold a password (rtsp://user:password@..)
  while (flock(file.fd, LOCK_EX) != 0) {
    if (errno != EINTR) return failed();
  }
  struct stat st{};
  if (fstat(file.fd, &st) != 0) return failed();
  const std::string last = Tail(file.fd, st.st_size, 1);

  json::Writer w;
  w.BeginObject()
      .Key("seq")
      .Integer(LastNumber(file.fd, st.st_size) + 1)
      .Key("timestamp")
      .String(Now())
      .Key("pid")
      .Integer(getpid());
  w.Key("clientName")
      .String(entry.client_name)
      .Key("clientVersion")
      .String(entry.client_version)
      .Key("mode")
      .String(entry.mode);
  w.Key("method")
      .String(entry.method)
      .Key("toolOrResource")
      .String(entry.target);
  w.Key("requestJson")
      .String(entry.request)
      .Key("responseJson")
      .String(entry.response);
  w.Key("durationMs")
      .Number(entry.ms)
      .Key("ok")
      .Boolean(entry.ok)
      .Key("errorSummary")
      .String(entry.error)
      .Key("told")
      .String(entry.told)
      .End();
  const std::string line = (last.empty() || last == "\n" ? "" : "\n") +
                           w.str() +
                           "\n";  // after a line that was cut off, a new one
  const ssize_t n = ::write(file.fd, line.data(), line.size());
  if (n < 0) return failed();
  return n == static_cast<ssize_t>(line.size())
             ? std::nullopt
             : std::optional<std::string>("cannot write all of " + path);
}

std::vector<Done> AuditLog::Last(size_t most) const {
  return Newest(folder_, most, DoneOf);
}

std::optional<Visit> AuditLog::LastVisit() const {
  const auto last = Newest(folder_, 1, VisitOf);
  return last.empty() ? std::nullopt : std::optional(last[0]);
}

}  // namespace gps::ai
