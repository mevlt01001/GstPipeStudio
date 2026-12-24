// cli.h – a command-line tool's process plumbing: its one JSON line on the real
// stdout, its help, its version, and its stop signals.
// Secret: file descriptors, signals, where the program is, what it was called
// and which version it is. A plugin that prints to stdout cannot break the JSON
// line; SIGINT and SIGTERM become a stop request, and the process ends on its
// own a set time later even if GStreamer hangs.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_CLI_CLI_H_
#define GPS_OS_CLI_CLI_H_

#include <cstdint>
#include <string>

namespace gps::os {

// From construction on, fd 1 is stderr; only Line() reaches the real stdout.
// One per process, made first.
class JsonOut {
 public:
  JsonOut();
  void Line(const std::string& json);  // the text and a newline, written whole

 private:
  int saved_ = 1;
};

// The version every program of the studio has: "1.0.0".
std::string Version();

// Whether the only argument is -h, --help or --version; the answer is then on
// stdout, and the program ends with 0. help names the program as it is built; a
// link's name is written instead when it was started by one, so an example can
// be typed as it stands. gstreamer: the version of the one in use. Before
// JsonOut and GStreamer.
bool Answered(int argc, char** argv, std::string help,
              const std::string& gstreamer);

// SIGINT and SIGTERM set StopRequested(); force_end_ms after the first one the
// process ends (SIGALRM's default action).
void CatchStopSignals(std::int64_t force_end_ms);
bool StopRequested();
// True when stdin's other end was closed: the process that feeds this one went
// away.
bool InputEnded();
// The folder this program is in, however it was started.
std::string ProgramFolder();

}  // namespace gps::os

#endif  // GPS_OS_CLI_CLI_H_
