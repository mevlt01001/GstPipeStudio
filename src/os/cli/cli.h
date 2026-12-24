// cli.h – a command-line tool's process plumbing: its answer on the real
// stdout, its help, and its stop signals.
// Secret: file descriptors, signals, terminals, where the program is and what
// it was called. A plugin that prints to stdout cannot break the answer; SIGINT
// and SIGTERM become a stop request, and the process ends on its own a set time
// later even if GStreamer hangs.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_CLI_CLI_H_
#define GPS_OS_CLI_CLI_H_

#include <string>

namespace gps::os {

// The answer. From construction on, fd 1 is stderr; only Line() and Draw()
// reach the real stdout. One per process, made first.
class JsonOut {
 public:
  JsonOut();  // for programs only
  // For a person too: takes --json out of the arguments.
  JsonOut(int* argc, char** argv);

  // Whether a person reads the answer: stdout is a terminal, and --json was not
  // asked for.
  bool ForPerson() const { return for_person_; }
  void Line(const std::string& text);  // and a newline, written whole
  // On a terminal: these lines in place of those it drew last, cut to the
  // room there is.
  void Draw(const std::string& lines);
  // A line of the log, on stderr; left out when it would come between what a
  // person reads.
  void Log(const std::string& line) const;

 private:
  void Write(const std::string& text) const;
  int saved_ = 1;
  bool for_person_ = false;
  bool log_ = true;
  int drawn_ = 0;  // lines, by the last Draw()
};

// Whether the only argument is -h or --help; text is then on stdout, and the
// program ends with 0. text names the program as it is built; a link's name
// is written instead when it was started by one, so an example can
// be typed as it stands. Before JsonOut and GStreamer.
bool Helped(int argc, char** argv, std::string text);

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
