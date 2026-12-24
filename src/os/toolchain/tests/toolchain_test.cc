// toolchain_test.cc – os.toolchain: how a build ends, with stand-ins for cmake
// and pkg-config; the compiler's lines. A real build is tested on gps-element.
// SPDX-License-Identifier: MIT
#include "os/toolchain/toolchain.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "os/files/files.h"
#include "testing/check.h"

namespace os = gps::os;
namespace testing = gps::testing;
using End = os::BuildResult::End;
using gps::testing::Contains;

namespace {

void Script(const std::string& path, const std::string& body) {
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
}

// Also when nobody has asked how it ended: in a container without an init its
// number stays.
bool Ended(pid_t pid) {
  const std::string state =
      os::ReadFile("/proc/" + std::to_string(pid) + "/stat").value_or("");
  return state.empty() || Contains(state, ") Z");
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-toolchain");
  const std::string tools = tmp.path() + "/bin", said = tmp.path() + "/said",
                    folder = tmp.path() + "/build";
  mkdir(tools.c_str(), 0755);
  mkdir(folder.c_str(), 0755);
  setenv("PATH", tools.c_str(), 1);
  const os::CMakeBuild project{
      "/src dir", folder, {{"X_DIR", "/x y"}}, {"one", "two"}};
  std::vector<std::string> lines;
  auto hear = [&](const std::string& l) { lines.push_back(l); };
  auto build = [&] {
    lines.clear();
    return os::Build(project, hear, {});
  };
  auto has = [&](const std::string& line) {
    for (const std::string& l : lines) {
      if (l == line) return true;
    }
    return false;
  };

  // a program that is missing is named, one after another
  GPS_CHECK(build().end == End::kMissingTool && has("cmake was not found"));
  GPS_CHECK(!os::CanBuild({}));
  Script(tools + "/cmake",
         "echo \"cmake $LC_ALL\"; for a; do echo \"<$a>\" >> " + said +
             "; done\n");
  GPS_CHECK(build().end == End::kMissingTool &&
            has("pkg-config was not found"));
  Script(tools + "/pkg-config", "echo no package 'two' >&2; exit 1\n");
  GPS_CHECK(build().end == End::kMissingTool && has("c++ was not found"));
  Script(tools + "/c++", "");

  GPS_CHECK(build().end == End::kMissingPackages && has("no package two") &&
            has("$ " + tools + "/pkg-config --exists --print-errors one two"));
  GPS_CHECK(!os::CanBuild({"one", "two"}));
  GPS_CHECK(!os::Exists(said));  // and cmake was not started
  Script(tools + "/pkg-config", "exit 0\n");
  GPS_CHECK(os::CanBuild({"one", "two"}));

  auto r = build();
  GPS_CHECK(r.end == End::kOk && r.diagnostics.empty() && has("cmake C"));
  const std::string configure =
      "<-S>\n</src dir>\n<-B>\n<" + folder +
      ">\n<-DCMAKE_BUILD_TYPE=RelWithDebInfo>\n<-DCMAKE_EXPORT_COMPILE_"
      "COMMANDS=ON>\n<-DX_DIR=/x "
      "y>\n";
  const std::string compile =
      "<--build>\n<" + folder + ">\n<--parallel>\n<4>\n";
  GPS_CHECK_EQ(os::ReadFile(said).value_or(""),
               configure + "<-G>\n<Unix Makefiles>\n" + compile);
  Script(tools + "/ninja", "");
  unlink(said.c_str());
  build();
  GPS_CHECK(Contains(os::ReadFile(said).value_or(""), "<-G>\n<Ninja>\n"));
  std::ofstream(folder + "/CMakeCache.txt") << "x";
  unlink(said.c_str());
  build();
  GPS_CHECK_EQ(os::ReadFile(said).value_or(""),
               configure + compile);  // the folder has its generator

  Script(tools + "/cmake", "[ \"$1\" = --build ] || { echo bad; exit 1; }\n");
  GPS_CHECK(build().end == End::kConfigureFailed && has("bad"));
  Script(tools + "/cmake",
         "[ \"$1\" = --build ] || exit 0\nprintf 'a.cpp:3:5: error: "
         "no\\r\\na.cpp:4: warning: hm'; exit 2\n");
  r = build();
  GPS_CHECK(r.end == End::kCompileFailed && has("a.cpp:3:5: error: no") &&
            has("a.cpp:4: warning: hm") && r.diagnostics.size() == 2);
  Script(tools + "/cmake", "kill -SEGV $$\n");
  GPS_CHECK(build().end == End::kConfigureFailed);
  Script(tools + "/cmake", "");
  chmod((tools + "/cmake").c_str(), 0755);
  std::ofstream(tools + "/cmake") << "#!/nonexistent/sh\n";
  GPS_CHECK(build().end == End::kConfigureFailed &&
            has("No such file or directory"));

  {  // stopped: everything it started ends too, also what ignores SIGTERM
    const std::string pids = tmp.path() + "/pids";
    Script(tools + "/cmake",
           "echo begun\n/bin/sh -c \"trap '' TERM; echo \\$\\$ >> " + pids +
               "; /bin/sleep 30 & echo \\$! >> " + pids +
               "; wait; /bin/sleep 30\" &\nwait\n");
    const auto begin = std::chrono::steady_clock::now();
    lines.clear();
    r = os::Build(project, hear, [&] {
      const std::string written = os::ReadFile(pids).value_or("");
      return std::count(lines.begin(), lines.end(), "begun") > 0 &&
             std::count(written.begin(), written.end(), '\n') >= 2;  // both
                                                                     // pids
    });
    const auto took = std::chrono::steady_clock::now() - begin;
    GPS_CHECK(r.end == End::kStopped);
    GPS_CHECK(took < std::chrono::seconds(5));
    std::ifstream all(pids);
    int count = 0;
    for (pid_t pid; all >> pid; ++count) {
      bool gone = false;
      for (int i = 0; i < 50 && !(gone = Ended(pid)); ++i) usleep(20'000);
      GPS_CHECK(gone);
    }
    GPS_CHECK_EQ(count, 2);
  }
  {  // something left running does not keep the build from ending
    Script(tools + "/cmake", "/bin/sleep 3 &\nexit 0\n");
    const auto begin = std::chrono::steady_clock::now();
    GPS_CHECK(build().end == End::kOk);
    GPS_CHECK(std::chrono::steady_clock::now() - begin <
              std::chrono::seconds(2));
  }
  {  // the compiler's lines
    const auto all = os::DiagnosticsOf(
        "/a b/c.cpp:12:3: error: expected ';' before '}'\n"
        "x.h:7: fatal error: y.h: No such file \n"
        "C:1:2:3: note: odd\n"
        "x.cpp: In function 'int main()':\n"
        "x.cpp:1:2:error: no space\nx.cpp:1:2: erroneous: x\n: 1: error: "
        "x\nCMake Error at CMakeLists.txt:3 (x):\n"
        "x.cpp:9:1: warning: a: b:3:4: error: c");
    GPS_CHECK_EQ(all.size(), size_t(4));
    if (all.size() == 4) {
      GPS_CHECK(all[0].file == "/a b/c.cpp" && all[0].line == 12 &&
                all[0].column == 3 && all[0].severity == "error" &&
                all[0].message == "expected ';' before '}'");
      GPS_CHECK(all[1].file == "x.h" && all[1].line == 7 &&
                all[1].column == 0 && all[1].severity == "fatal error" &&
                all[1].message == "y.h: No such file");
      GPS_CHECK(all[2].file == "C:1" && all[2].line == 2 && all[2].column == 3);
      GPS_CHECK(all[3].severity == "warning" &&
                all[3].message == "a: b:3:4: error: c");
    }
    os::DiagnosticsOf(
        "x.cpp:1:1: error: " +
        std::string(5'000'000, 'x'));  // no limit on a line's length
  }
  {  // one file checked without building: the compiler's own command, made
     // to check the text
    std::ofstream(folder + "/compile_commands.json")
        << "[{\"directory\": \"" << folder
        << "\", \"file\": \"/src dir/a.cpp\","
        << " \"command\": \"" << tools
        << "/c++ -DX \\\"-I/inc lude\\\" -o a.o -MD -MF a.d -c \\\"/src "
           "dir/a.cpp\\\"\"}]";
    Script(tools + "/c++",
           "for a; do echo \"<$a>\" >> " + said +
               "; done\necho \"$3:1:1: warning: odd\"; exit 1\n");
    unlink(said.c_str());
    const os::BuildResult r =
        os::CheckSyntax(project, "/src dir/a.cpp", "int x\n", {});
    const std::string checked = folder + "/gps-syntax-check.cpp";
    GPS_CHECK_EQ(os::ReadFile(said).value_or(""),
                 "<-DX>\n<-I/inc lude>\n<" + checked + ">\n<-fsyntax-only>\n");
    GPS_CHECK_EQ(os::ReadFile(checked).value_or(""), "int x\n");
    GPS_CHECK(r.end == End::kCompileFailed && r.diagnostics.size() == 1);
    if (r.diagnostics.size() == 1) {
      GPS_CHECK(r.diagnostics[0].file == "/src dir/a.cpp" &&
                r.diagnostics[0].line == 1 &&
                r.diagnostics[0].severity == "warning");
    }
    GPS_CHECK(os::CheckSyntax(project, "/src dir/b.cpp", "", {}).end ==
              End::kConfigureFailed);  // no command for it
  }
  return testing::Finish("toolchain_test");
}
