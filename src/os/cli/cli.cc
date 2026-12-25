// cli.cc – see cli.h.
// SPDX-License-Identifier: MIT
#include "os/cli/cli.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace gps::os {
namespace {

volatile sig_atomic_t g_stop = 0, g_interrupted = 0;
std::int64_t g_force_end_ms = 0;
// What a forced end says. It is not changed once it is there, and stays while
// the next is made: the signal may come just then.
struct LastWords {
  std::string line;
  int fd, exit_code;
};
std::atomic<const LastWords*> g_last_words{nullptr};
static_assert(std::atomic<const LastWords*>::is_always_lock_free,
              "read in a signal handler");

void ArmForceEnd(std::int64_t ms) {
  itimerval cut{};
  cut.it_value.tv_sec = ms / 1000;
  cut.it_value.tv_usec = (ms % 1000) * 1000;
  setitimer(ITIMER_REAL, &cut, nullptr);
}

void OnStop(int signal_number) {
  if (signal_number == SIGINT && g_interrupted) {
    signal(SIGINT, SIG_DFL);  // Ctrl+C again: it ends when this returns
    raise(SIGINT);
    return;
  }
  if (signal_number == SIGINT) g_interrupted = 1;
  if (g_stop) return;
  g_stop = 1;
  ArmForceEnd(g_force_end_ms);
}

void OnForcedEnd(int) {
  constexpr std::string_view kWhy =
      "It did not end by itself, so it was ended by force.\n";
  if (write(STDERR_FILENO, kWhy.data(), kWhy.size()) < 0) _exit(1);
  const LastWords* last = g_last_words;
  if (last == nullptr) _exit(1);
  const auto written = write(last->fd, last->line.data(), last->line.size());
  _exit(written < 0 ? 1 : last->exit_code);
}

void Catch(int signal_number, void (*handler)(int)) {
  struct sigaction action{};
  action.sa_handler = handler;
  sigaction(signal_number, &action, nullptr);
}

// This program's file; argv[0] may be a name in PATH or a link.
std::string Program() {
  char path[4096];
  const ssize_t n = readlink("/proc/self/exe", path, sizeof path);
  return {path, n > 0 ? static_cast<size_t>(n) : 0};
}

std::string NameOf(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

// The first characters of a UTF-8 text.
std::string Cut(const std::string& text, int characters) {
  size_t end = 0;
  while (end < text.size() && characters-- > 0) {
    ++end;
    while (end < text.size() && (text[end] & 0xC0) == 0x80) ++end;
  }
  return text.substr(0, end);
}

// Lines of at most so many characters, broken at a space where there is one.
std::vector<std::string> Wrapped(const std::string& text, int characters) {
  std::vector<std::string> out;
  std::istringstream all(text);
  for (std::string line; std::getline(all, line);) {
    for (std::string part; (part = Cut(line, characters)) != line;) {
      const size_t space =
          line[part.size()] == ' ' ? part.size() : part.rfind(' ');
      const bool at_space = space != std::string::npos && space > 0;
      if (at_space) part.resize(space);
      line.erase(0, part.size() + (at_space ? 1 : 0));
      out.push_back(part);
    }
    out.push_back(line);
  }
  return out;
}

// How much of a table's width can be shown without a column cut in two, and how
// many columns are not. The first, the names, is cut when there is no room.
struct Shown {
  int characters = 0;
  size_t left_out = 0;
};
Shown WholeColumns(const std::vector<std::string>& rows, int characters) {
  std::vector<bool> used;  // whether a row has something at this place
  for (const std::string& row : rows) {
    size_t at = 0;
    for (const char c : row) {
      if ((c & 0xC0) == 0x80) continue;  // the character before goes on
      if (used.size() <= at) used.resize(at + 1);
      if (c != ' ') used[at] = true;
      ++at;
    }
  }
  used.resize(used.size() + 2);
  std::vector<int> ends;  // of the columns
  size_t fit = 0;
  for (size_t at = 0; at + 2 < used.size(); ++at) {
    if (!used[at] || used[at + 1] || used[at + 2]) continue;
    ends.push_back(static_cast<int>(at) + 1);
    if (ends.back() <= characters) ++fit;
  }
  if (fit == 0) return {characters, ends.empty() ? 0 : ends.size() - 1};
  return {ends[fit - 1], ends.size() - fit};
}

// "… 3 more rows, 1 more column: enlarge the window"; "" when all is there.
std::string LeftOut(size_t rows, size_t columns) {
  if (rows == 0 && columns == 0) return "";
  const auto more = [](size_t n, const std::string& what) {
    return n == 0 ? ""
                  : std::to_string(n) + " more " + what + (n == 1 ? "" : "s");
  };
  return "… " + more(rows, "row") + (rows > 0 && columns > 0 ? ", " : "") +
         more(columns, "column") + ": " +
         (columns == 0 ? "make the window higher"
          : rows == 0  ? "make the window wider"
                       : "enlarge the window");
}

}  // namespace

JsonOut::JsonOut() {
  std::fflush(stdout);
  saved_ = fcntl(
      1, F_DUPFD_CLOEXEC,
      3);  // ours alone: a child that held it would keep our reader waiting
  dup2(2, 1);
}

JsonOut::JsonOut(int* argc, char** argv) : JsonOut() {
  char** const end = argv + *argc;
  char** const kept = std::remove_if(argv + 1, end, [](const char* a) {
    return std::string_view(a) == "--json";
  });
  for_person_ = kept == end && isatty(saved_) == 1;
  log_ = !for_person_ || isatty(STDERR_FILENO) == 0;
  *argc = static_cast<int>(kept - argv);
  argv[*argc] = nullptr;
}

bool JsonOut::Write(const std::string& text) const {
  for (size_t done = 0; done < text.size();) {
    const ssize_t n = write(saved_, text.data() + done, text.size() - done);
    if (n < 0 && errno == EINTR) continue;  // a stop was asked for
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

bool JsonOut::Line(const std::string& text) {
  drawn_ = 0;
  return Write(text + "\n");
}

void JsonOut::Draw(const std::string& title, const std::string& table,
                   const std::string& words) {
  winsize window{};
  ioctl(saved_, TIOCGWINSZ, &window);
  const int columns = window.ws_col > 0 ? window.ws_col : 80;
  // The cursor waits in the row below them.
  const size_t most = window.ws_row > 1 ? window.ws_row - 1 : 23;

  std::vector<std::string> shown = Wrapped(title, columns);
  shown.emplace_back();
  std::vector<std::string> below = Wrapped(words, columns);
  if (!below.empty()) below.emplace_back();
  std::vector<std::string> rows;
  std::istringstream all(table);
  for (std::string row; std::getline(all, row);) rows.push_back(row);
  const size_t taken = shown.size() + 1 + below.size();
  const size_t room = most > taken ? most - taken : 1;
  const Shown whole = WholeColumns(rows, columns);
  size_t kept = rows.size();
  std::vector<std::string> rest = Wrapped(LeftOut(0, whole.left_out), columns);
  while (kept > 0 && kept + rest.size() > room) {
    --kept;
    rest = Wrapped(LeftOut(rows.size() - kept, whole.left_out), columns);
  }
  rows.resize(kept);
  for (const std::string& row : rows) {
    shown.push_back(Cut(row, whole.characters));
  }
  shown.insert(shown.end(), rest.begin(), rest.end());
  shown.emplace_back();
  shown.insert(shown.end(), below.begin(), below.end());
  shown.resize(std::min(shown.size(), most));

  std::string text = drawn_ > 0 ? "\x1b[" + std::to_string(drawn_) + "A\r" : "";
  // Cleared before it is written: behind a full line the last character goes.
  for (const std::string& line : shown) text += "\x1b[K" + line + "\n";
  Write(text + "\x1b[J");  // and nothing below them
  drawn_ = static_cast<int>(shown.size());
}

void JsonOut::Log(const std::string& line) const {
  if (log_) std::fprintf(stderr, "%s\n", line.c_str());
}

void CatchStopSignals(std::int64_t force_end_ms) {
  g_force_end_ms = force_end_ms;
  Catch(SIGALRM, OnForcedEnd);
  Catch(SIGINT, OnStop);
  Catch(SIGTERM, OnStop);
}

void ForceEndIn(std::int64_t after_ms) {
  Catch(SIGALRM, OnForcedEnd);
  ArmForceEnd(after_ms);
}

void WhenInputEnds(std::function<void()> then) {
  std::thread([then = std::move(then)] {
    pollfd in{0, POLLRDHUP, 0};  // only its end wakes this
    while (poll(&in, 1, -1) < 0 && errno == EINTR) {
    }
    if (InputEnded()) then();
  }).detach();
}

void StillEnding() {
  itimerval left{};
  getitimer(ITIMER_REAL, &left);
  const std::int64_t ms =
      left.it_value.tv_sec * 1000 + left.it_value.tv_usec / 1000;
  if (ms > 0 && ms < g_force_end_ms) ArmForceEnd(g_force_end_ms);
}

void ForceEndSays(const JsonOut& out, const std::string& line, int exit_code) {
  static std::mutex mutex;
  static auto* said = new std::deque<LastWords>;  // for a signal at exit
  const std::lock_guard<std::mutex> lock(mutex);
  said->push_back({line.empty() ? "" : line + "\n", out.saved_, exit_code});
  g_last_words = &said->back();
  if (said->size() > 2) said->pop_front();
}

void AnswerFound(const JsonOut& out, const std::string& line, int exit_code,
                 std::int64_t most_ms) {
  ForceEndSays(out, line, exit_code);
  if (!StopRequested()) ForceEndIn(most_ms);
}

int LastLine(JsonOut& out, const std::string& line, int exit_code,
             std::int64_t most_ms) {
  ForceEndIn(0);  // a long answer may be read slowly
  ForceEndSays(out, "", 1);
  if (StopRequested()) ForceEndIn(most_ms);
  if (!out.Line(line)) exit_code = 1;
  ForceEndSays(out, "", exit_code);
  ForceEndIn(most_ms);
  return exit_code;
}

bool StopRequested() { return g_stop != 0; }

std::string ProgramFolder() {
  const std::string program = Program();
  return program.substr(0, program.find_last_of('/'));
}

std::string InShell(const std::string& word) {
  constexpr std::string_view kPlain =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-./"
      ":=,+@%";
  if (!word.empty() && word.find_first_not_of(kPlain) == std::string::npos) {
    return word;
  }
  std::string quoted = "'";
  for (const char c : word) quoted += c == '\'' ? "'\\''" : std::string(1, c);
  return quoted + "'";
}

std::string Version() { return GPS_VERSION; }

bool Answered(int argc, char** argv, std::string help,
              const std::string& gstreamer) {
  if (argc != 2) return false;
  const std::string asked = argv[1];
  const std::string built = NameOf(Program()), called = NameOf(argv[0]);
  if (asked == "--version") {
    std::printf("%s %s (GStreamer %s)\n", called.c_str(), Version().c_str(),
                gstreamer.c_str());
    return true;
  }
  if (asked != "-h" && asked != "--help") return false;
  for (size_t at = 0; !built.empty() && !called.empty() &&
                      (at = help.find(built, at)) != std::string::npos;
       at += called.size()) {
    help.replace(at, built.size(), called);
  }
  std::fputs(help.c_str(), stdout);
  return true;
}

bool InputEnded() {
  pollfd in{0, POLLIN | POLLRDHUP, 0};
  return poll(&in, 1, 0) == 1 &&
         (in.revents & (POLLHUP | POLLRDHUP | POLLERR)) != 0;
}

}  // namespace gps::os
