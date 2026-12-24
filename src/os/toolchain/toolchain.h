// toolchain.h – building a CMake project.
// Secret: which programs do it and with which arguments, how their output is
// read, how a build is stopped. What is built is its user's (forge.workshop).
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_TOOLCHAIN_TOOLCHAIN_H_
#define GPS_OS_TOOLCHAIN_TOOLCHAIN_H_

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gps::os {

struct Diagnostic {  // one thing the compiler said about a place in a file
  std::string file, severity,
      message;  // severity: "fatal error", "error", "warning", "note"
  int line = 0, column = 0;  // 0 = not told
};

struct CMakeBuild {
  std::string source, build;  // absolute folders; build is made
  std::vector<std::pair<std::string, std::string>> variables;  // CMake's -D
  std::vector<std::string> packages;  // pkg-config must know them
};

struct BuildResult {
  enum class End {
    kOk,
    kMissingTool,
    kMissingPackages,
    kConfigureFailed,
    kCompileFailed,
    kStopped
  };
  End end = End::kOk;
  std::string output;  // every line, the commands too
  std::vector<Diagnostic> diagnostics;
};

// What a user without them installs, as a shell line.
extern const char* const kInstallTools;
// Whether the programs that Build starts are here, and these packages.
bool CanBuild(const std::vector<std::string>& packages);

// Blocks until it is built, failed or stopped. line hears each line as it
// comes; stop is asked all the while, and true ends the build with everything
// it started. Both may be empty.
BuildResult Build(const CMakeBuild& what,
                  const std::function<void(const std::string&)>& line,
                  const std::function<bool()>& stop);
// One file of the project checked without building it: the project is
// configured once, then the compiler's own command for that file is run with
// -fsyntax-only on this text (what is being written, not yet saved). The
// diagnostics name the file. Blocks; stop as in Build.
BuildResult CheckSyntax(const CMakeBuild& what, const std::string& file,
                        const std::string& text,
                        const std::function<bool()>& stop);

std::vector<Diagnostic> DiagnosticsOf(const std::string& output);
// The last lines of the output, after a newline, when the build failed and no
// diagnostic is an error: what CMake or the linker said. Otherwise "".
std::string Unexplained(const BuildResult& result);

}  // namespace gps::os

#endif  // GPS_OS_TOOLCHAIN_TOOLCHAIN_H_
