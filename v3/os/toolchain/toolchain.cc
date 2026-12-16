// toolchain.cc – see toolchain.h.
// SPDX-License-Identifier: MIT
#include "os/toolchain/toolchain.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "os/files/files.h"
#include "os/process/process.h"

namespace gps::os {

const char* const kInstallTools =
    "sudo apt install build-essential cmake ninja-build pkg-config "
    "libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev";

namespace {

using Clock = std::chrono::steady_clock;
using End = BuildResult::End;

constexpr int kPollMs = 20;  // how often stop is asked
constexpr std::int64_t kKillAfterTermMs = 2000;
constexpr int kTailLines = 20;  // of an output that is shown to say why
const char* const kJobs = "4";  // compilers at a time: one may need a gigabyte

struct Step {
  std::vector<std::string> argv;
  End failed;  // what it means when it fails
};

class Building {
 public:
  Building(const std::function<void(const std::string&)>& line,
           const std::function<bool()>& stop)
      : line_(line), stop_(stop) {}

  BuildResult result;

  void say(const std::string& line) {
    result.output += line + '\n';
    if (line_) line_(line);
  }

  // True when the program ended well; result.end says why otherwise.
  bool play(const Step& step) {
    std::string command = "$";
    for (const std::string& word : step.argv) command += " " + word;
    say(command);
    result.end = step.failed;
    int ends[2];
    if (pipe2(ends, O_CLOEXEC) != 0) return say(std::strerror(errno)), false;
    fcntl(ends[0], F_SETFL, O_NONBLOCK);
    Launch launch;
    launch.argv = step.argv;
    launch.env = {{"LC_ALL", "C"}};  // the messages DiagnosticsOf reads
    launch.out = launch.err = ends[1];
    launch.own_group = true;
    auto started = Process::start(launch);
    close(ends[1]);
    if (auto* why = std::get_if<std::string>(&started)) {
      say(*why);
    } else if (hear(*std::get<std::unique_ptr<Process>>(started), ends[0])) {
      result.end = End::kOk;
    }
    close(ends[0]);
    return result.end == End::kOk;
  }

 private:
  // Its lines until it ends; true when it ended with 0.
  bool hear(Process& process, int out) {
    Lines lines;
    auto listen = [&] {
      pollfd in{out, POLLIN, 0};
      poll(&in, 1, kPollMs);
      const bool open = lines.read(out);
      while (auto line = lines.next()) {
        if (!line->empty() && line->back() == '\r') line->pop_back();
        say(*line);
      }
      return open;
    };
    while (!process.WaitExit(0)) {
      if (stop_ && stop_()) {
        result.end = End::kStopped;
        end(process, listen);
        return false;
      }
      if (!listen()) {
        process.WaitExit(kPollMs);  // it closed its output and is about to end
      }
    }
    listen();  // not until the output ends: something it left running may hold
               // it
    if (const std::string last = lines.rest(); !last.empty()) say(last);
    return process.ExitCode() == 0;
  }

  // The programs it started have the same output: when that ends, all of them
  // are gone. Until then the first one is not reaped, so that its group can
  // still be reached.
  template <class Listen>
  void end(Process& process, Listen listen) {
    process.signal(SIGTERM);
    for (const auto begin = Clock::now(); listen();) {
      if (Clock::now() - begin > std::chrono::milliseconds(kKillAfterTermMs)) {
        break;
      }
    }
    process.signal(SIGKILL);
    process.WaitExit(-1);
  }

  const std::function<void(const std::string&)>& line_;
  const std::function<bool()>& stop_;
};

bool digit(char c) { return c >= '0' && c <= '9'; }
bool space(char c) { return c == ' ' || c == '\t'; }

// "<file>:<line>[:<column>]: <severity>: <message>", as GCC and Clang write it.
// Read by hand: std::regex runs out of stack on the long lines templates make.
std::optional<Diagnostic> DiagnosticOf(const std::string& line) {
  size_t at = 0;
  auto number = [&](int& into) {  // ":<digits>"
    size_t i = at + 1;
    if (at >= line.size() || line[at] != ':' || i >= line.size() ||
        !digit(line[i])) {
      return false;
    }
    for (into = 0; i < line.size() && digit(line[i]) && into < 100'000'000;
         ++i) {
      into = into * 10 + (line[i] - '0');
    }
    at = i;
    return true;
  };
  auto gap = [&] {  // ":" and spaces
    if (at >= line.size() || line[at] != ':') return false;
    const size_t from = ++at;
    while (at < line.size() && space(line[at])) ++at;
    return at > from;
  };
  for (size_t colon = line.find(':', 1); colon != std::string::npos;
       colon = line.find(':', colon + 1)) {
    Diagnostic d;
    at = colon;
    if (!number(d.line)) continue;
    number(d.column);
    if (!gap()) continue;
    for (const char* severity : {"fatal error", "error", "warning", "note"}) {
      const size_t start = at;
      if (line.compare(at, std::strlen(severity), severity) == 0) {
        at += std::strlen(severity);
        if (gap()) {
          d.file = line.substr(0, colon);
          d.severity = severity;
          d.message = line.substr(at);
          while (!d.message.empty() && space(d.message.back())) {
            d.message.pop_back();
          }
          return d;
        }
      }
      at = start;
    }
  }
  return std::nullopt;
}

}  // namespace

std::vector<Diagnostic> DiagnosticsOf(const std::string& output) {
  std::vector<Diagnostic> out;
  for (size_t begin = 0; begin < output.size();) {
    const size_t end = std::min(output.find('\n', begin), output.size());
    if (auto d = DiagnosticOf(output.substr(begin, end - begin))) {
      out.push_back(std::move(*d));
    }
    begin = end + 1;
  }
  return out;
}

std::string unexplained(const BuildResult& result) {
  const auto& all = result.diagnostics;
  if ((result.end != BuildResult::End::kConfigureFailed &&
       result.end != BuildResult::End::kCompileFailed) ||
      std::any_of(all.begin(), all.end(), [](const Diagnostic& d) {
        return d.severity == "error" || d.severity == "fatal error";
      })) {
    return "";
  }
  const std::string text =
      "\n" + result.output.substr(0, result.output.find_last_not_of('\n') + 1);
  size_t at = text.size();
  for (int lines = 0; at != 0 && lines < kTailLines; ++lines) {
    at = text.rfind('\n', at - 1);
  }
  return text.substr(at);
}

BuildResult build(const CMakeBuild& what,
                  const std::function<void(const std::string&)>& line,
                  const std::function<bool()>& stop) {
  Building building(line, stop);
  const std::string cmake = FindProgram("cmake"),
                    pkg_config = FindProgram("pkg-config");
  for (const auto& [name, path] :
       {std::pair<std::string, std::string>{"cmake", cmake},
        {"pkg-config", pkg_config},
        {"c++", FindProgram("c++")}}) {
    if (!path.empty()) continue;
    building.say(name + " was not found");
    building.result.end = End::kMissingTool;
    return building.result;
  }
  std::vector<std::string> packages{pkg_config, "--exists", "--print-errors"};
  packages.insert(packages.end(), what.packages.begin(), what.packages.end());
  std::vector<std::string> configure{
      cmake, "-S",       what.source,
      "-B",  what.build, "-DCMAKE_BUILD_TYPE=RelWithDebInfo"};
  for (const auto& [name, value] : what.variables) {
    configure.push_back("-D" + name + "=" + value);
  }
  if (!exists(what.build + "/CMakeCache.txt")) {  // the generator of a build
                                                  // folder cannot change
    configure.push_back("-G");
    configure.push_back(FindProgram("ninja").empty() ? "Unix Makefiles"
                                                     : "Ninja");
  }
  std::vector<Step> steps{{packages, End::kMissingPackages},
                          {configure, End::kConfigureFailed},
                          {{cmake, "--build", what.build, "--parallel", kJobs},
                           End::kCompileFailed}};
  if (what.packages.empty()) steps.erase(steps.begin());
  for (const Step& step : steps) {
    if (!building.play(step)) break;
  }
  building.result.diagnostics = DiagnosticsOf(building.result.output);
  return building.result;
}

}  // namespace gps::os
