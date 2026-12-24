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
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "json/json.h"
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

  void Say(const std::string& line) {
    result.output += line + '\n';
    if (line_) line_(line);
  }

  // True when the program ended well; result.end says why otherwise.
  bool Play(const Step& step) {
    std::string command = "$";
    for (const std::string& word : step.argv) command += " " + word;
    Say(command);
    result.end = step.failed;
    int ends[2];
    if (pipe2(ends, O_CLOEXEC) != 0) return Say(std::strerror(errno)), false;
    fcntl(ends[0], F_SETFL, O_NONBLOCK);
    Launch launch;
    launch.argv = step.argv;
    launch.env = {{"LC_ALL", "C"}};  // the messages DiagnosticsOf reads
    launch.out = launch.err = ends[1];
    launch.own_group = true;
    auto started = Process::Start(launch);
    close(ends[1]);
    if (auto* why = std::get_if<std::string>(&started)) {
      Say(*why);
    } else if (Hear(*std::get<std::unique_ptr<Process>>(started), ends[0])) {
      result.end = End::kOk;
    }
    close(ends[0]);
    return result.end == End::kOk;
  }

 private:
  // Its lines until it ends; true when it ended with 0.
  bool Hear(Process& process, int out) {
    Lines lines;
    auto listen = [&] {
      pollfd in{out, POLLIN, 0};
      poll(&in, 1, kPollMs);
      const bool open = lines.Read(out);
      while (auto line = lines.Next()) {
        if (!line->empty() && line->back() == '\r') line->pop_back();
        Say(*line);
      }
      return open;
    };
    while (!process.WaitExit(0)) {
      if (stop_ && stop_()) {
        result.end = End::kStopped;
        End(process, listen);
        return false;
      }
      if (!listen()) {
        process.WaitExit(kPollMs);  // it closed its output and is about to end
      }
    }
    listen();  // not until the output ends: something it left running may hold
               // it
    if (const std::string last = lines.Rest(); !last.empty()) Say(last);
    return process.ExitCode() == 0;
  }

  // The programs it started have the same output: when that ends, all of them
  // are gone. Until then the first one is not reaped, so that its group can
  // still be reached.
  template <class Listen>
  void End(Process& process, Listen listen) {
    process.Signal(SIGTERM);
    for (const auto begin = Clock::now(); listen();) {
      if (Clock::now() - begin > std::chrono::milliseconds(kKillAfterTermMs)) {
        break;
      }
    }
    process.Signal(SIGKILL);
    process.WaitExit(-1);
  }

  const std::function<void(const std::string&)>& line_;
  const std::function<bool()>& stop_;
};

bool Digit(char c) { return c >= '0' && c <= '9'; }
bool Space(char c) { return c == ' ' || c == '\t'; }

// "<file>:<line>[:<column>]: <severity>: <message>", as GCC and Clang write it.
// Read by hand: std::regex runs out of stack on the long lines templates make.
std::optional<Diagnostic> DiagnosticOf(const std::string& line) {
  size_t at = 0;
  auto number = [&](int& into) {  // ":<digits>"
    size_t i = at + 1;
    if (at >= line.size() || line[at] != ':' || i >= line.size() ||
        !Digit(line[i])) {
      return false;
    }
    for (into = 0; i < line.size() && Digit(line[i]) && into < 100'000'000;
         ++i) {
      into = into * 10 + (line[i] - '0');
    }
    at = i;
    return true;
  };
  auto gap = [&] {  // ":" and spaces
    if (at >= line.size() || line[at] != ':') return false;
    const size_t from = ++at;
    while (at < line.size() && Space(line[at])) ++at;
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
          while (!d.message.empty() && Space(d.message.back())) {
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

std::string Unexplained(const BuildResult& result) {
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

namespace {

// CMake's configure command: the same for a build and for a check.
std::vector<std::string> ConfigureCommand(const CMakeBuild& what,
                                          const std::string& cmake) {
  std::vector<std::string> configure{cmake,
                                     "-S",
                                     what.source,
                                     "-B",
                                     what.build,
                                     "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                                     "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"};
  for (const auto& [name, value] : what.variables) {
    configure.push_back("-D" + name + "=" + value);
  }
  if (!Exists(what.build + "/CMakeCache.txt")) {  // the generator of a build
                                                  // folder cannot change
    configure.push_back("-G");
    configure.push_back(FindProgram("ninja").empty() ? "Unix Makefiles"
                                                     : "Ninja");
  }
  return configure;
}

// The first of the programs that is not here, or "".
std::string MissingProgram() {
  for (const char* name : {"cmake", "pkg-config", "c++"}) {
    if (FindProgram(name).empty()) return name;
  }
  return "";
}

std::vector<std::string> PackagesCommand(
    const std::vector<std::string>& packages) {
  std::vector<std::string> command{FindProgram("pkg-config"), "--exists",
                                   "--print-errors"};
  command.insert(command.end(), packages.begin(), packages.end());
  return command;
}

// A compile_commands.json "command": its words, as a shell would split them.
std::vector<std::string> Words(const std::string& command) {
  std::vector<std::string> words;
  std::string word;
  bool in_word = false, quoted = false;
  for (size_t i = 0; i < command.size(); ++i) {
    const char c = command[i];
    if (c == '\\' && i + 1 < command.size()) {
      word += command[++i];
      in_word = true;
    } else if (c == '"') {
      quoted = !quoted;
      in_word = true;
    } else if (c == ' ' && !quoted) {
      if (in_word) words.push_back(word);
      word.clear();
      in_word = false;
    } else {
      word += c;
      in_word = true;
    }
  }
  if (in_word) words.push_back(word);
  return words;
}

// The compiler's command for the file, made to check this other file only.
std::vector<std::string> SyntaxCommand(const std::string& commands,
                                       const std::string& file,
                                       const std::string& checked) {
  const auto all = json::Parse(commands);
  if (!all) return {};
  for (const json::Value& entry : all->items) {
    const json::Value* name = entry.Find("file");
    const json::Value* command = entry.Find("command");
    if (name == nullptr || command == nullptr || name->text != file) continue;
    std::vector<std::string> words = Words(command->text), argv;
    for (size_t i = 0; i < words.size(); ++i) {
      if (words[i] == "-o" || words[i] == "-MF" || words[i] == "-MT" ||
          words[i] == "-MQ") {
        ++i;
      } else if (words[i] == "-c" || words[i] == "-MD" || words[i] == "-MMD") {
      } else if (words[i] == file) {
        argv.push_back(checked);
      } else {
        argv.push_back(words[i]);
      }
    }
    argv.emplace_back("-fsyntax-only");
    return argv;
  }
  return {};
}

std::string Replaced(std::string text, const std::string& from,
                     const std::string& to) {
  for (size_t at = text.find(from); at != std::string::npos;
       at = text.find(from, at + to.size())) {
    text.replace(at, from.size(), to);
  }
  return text;
}

}  // namespace

BuildResult CheckSyntax(const CMakeBuild& what, const std::string& file,
                        const std::string& text,
                        const std::function<bool()>& stop) {
  const std::function<void(const std::string&)> quiet;  // Building keeps a
                                                        // reference to it
  const std::string commands = what.build + "/compile_commands.json";
  if (!Exists(commands)) {
    // Configured once: the build later goes on from here.
    const std::string cmake = FindProgram("cmake");
    const std::vector<std::string> configure = ConfigureCommand(what, cmake);
    Building configuring(quiet, stop);
    if (cmake.empty()) {
      configuring.Say("cmake was not found");
      configuring.result.end = End::kMissingTool;
      return configuring.result;
    }
    if (!configuring.Play({configure, End::kConfigureFailed})) {
      configuring.result.diagnostics = DiagnosticsOf(configuring.result.output);
      return configuring.result;
    }
  }
  Building checking(quiet, stop);
  const auto read = ReadFile(commands);
  const std::string checked = what.build + "/gps-syntax-check.cpp";
  const std::vector<std::string> argv =
      read ? SyntaxCommand(*read, file, checked) : std::vector<std::string>{};
  if (argv.empty()) {
    checking.Say("the compiler's command for " + file + " was not found");
    checking.result.end = End::kConfigureFailed;
    return checking.result;
  }
  if (auto why = WriteFileAtomic(checked, text)) {
    checking.Say(*why);
    checking.result.end = End::kCompileFailed;
    return checking.result;
  }
  checking.Play({argv, End::kCompileFailed});
  checking.result.output = Replaced(checking.result.output, checked, file);
  checking.result.diagnostics = DiagnosticsOf(checking.result.output);
  return checking.result;
}

bool CanBuild(const std::vector<std::string>& packages) {
  if (!MissingProgram().empty()) return false;
  const auto asked = Process::Start({PackagesCommand(packages), {}});
  const auto* process = std::get_if<std::unique_ptr<Process>>(&asked);
  return process && (*process)->WaitExit(-1) && (*process)->ExitCode() == 0;
}

BuildResult Build(const CMakeBuild& what,
                  const std::function<void(const std::string&)>& line,
                  const std::function<bool()>& stop) {
  Building building(line, stop);
  if (const std::string name = MissingProgram(); !name.empty()) {
    building.Say(name + " was not found");
    building.result.end = End::kMissingTool;
    return building.result;
  }
  const std::string cmake = FindProgram("cmake");
  const std::vector<std::string> packages = PackagesCommand(what.packages);
  const std::vector<std::string> configure = ConfigureCommand(what, cmake);
  std::vector<Step> steps{{packages, End::kMissingPackages},
                          {configure, End::kConfigureFailed},
                          {{cmake, "--build", what.build, "--parallel", kJobs},
                           End::kCompileFailed}};
  if (what.packages.empty()) steps.erase(steps.begin());
  for (const Step& step : steps) {
    if (!building.Play(step)) break;
  }
  building.result.diagnostics = DiagnosticsOf(building.result.output);
  return building.result;
}

}  // namespace gps::os
