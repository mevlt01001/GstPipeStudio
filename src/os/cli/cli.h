// cli.h – a command-line tool's process plumbing: its answer on the real
// stdout, its help, its version, and its stop signals.
// Secret: file descriptors, signals, terminals, what a shell takes for one
// word, where the program is, what it was called and which version it is. A
// plugin that prints to stdout cannot break the answer; SIGINT and SIGTERM
// become a stop request, and the process ends on its own a set time later even
// if GStreamer hangs.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_CLI_CLI_H_
#define GPS_OS_CLI_CLI_H_

#include <cstdint>
#include <functional>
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
  // And a newline, written whole; false: whoever reads it is gone.
  bool Line(const std::string& text);
  // On a terminal, in place of what it drew last: a title, a table, then words
  // about it. The sentences are wrapped to the room there is; the table gives
  // way: its last rows and its last columns are left out, never a part of one,
  // and a line says how many. Two spaces in every row divide two columns.
  void Draw(const std::string& title, const std::string& table,
            const std::string& words);
  // A line of the log, on stderr; left out when it would come between what a
  // person reads.
  void Log(const std::string& line) const;

 private:
  friend void ForceEndSays(const JsonOut& out, const std::string& line,
                           int exit_code);
  bool Write(const std::string& text) const;
  int saved_ = 1;
  bool for_person_ = false;
  bool log_ = true;
  int drawn_ = 0;  // lines, by the last Draw()
};

// A word of a command that somebody is told to type: in quotes where a shell
// would make something else of it.
std::string InShell(const std::string& word);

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
// process ends by force, with 1 and the words of ForceEndSays(). A second
// Ctrl+C ends it at once.
void CatchStopSignals(std::int64_t force_end_ms);
// Without a signal: by force in after_ms, unless it has ended by then; 0: not
// any more.
void ForceEndIn(std::int64_t after_ms);
// Calls then, on a thread of its own, once whoever feeds stdin has gone away
// (InputEnded): nobody else would end a program that hangs.
void WhenInputEnds(std::function<void()> then);
// It still ends as it was asked to: what is left until the forced end is at
// least force_end_ms again. From any thread; nothing while no end was asked
// for.
void StillEnding();
// What a forced end leaves on stdout, for whoever reads the answer: one line,
// "" nothing; and the code it ends with.
void ForceEndSays(const JsonOut& out, const std::string& line,
                  int exit_code = 1);
// The answer is known and only the way out is left, on which GStreamer may
// hang: the process has most_ms for it, then it ends by force with this answer.
// One that was asked to stop keeps the time it has.
void AnswerFound(const JsonOut& out, const std::string& line, int exit_code,
                 std::int64_t most_ms);
// The answer itself, written once: a forced end adds nothing to it any more,
// and comes most_ms after somebody has read it. Returns exit_code; 1 when it
// did not go out whole, and so does a forced end meanwhile.
int LastLine(JsonOut& out, const std::string& line, int exit_code,
             std::int64_t most_ms);
bool StopRequested();
// True when stdin's other end was closed: the process that feeds this one went
// away.
bool InputEnded();
// The folder this program is in, however it was started.
std::string ProgramFolder();

}  // namespace gps::os

#endif  // GPS_OS_CLI_CLI_H_
