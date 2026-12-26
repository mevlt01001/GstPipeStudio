// commands_test.cc – each command's rule for being off, and that no two
// commands share a key.
// SPDX-License-Identifier: MIT
#include "commands/commands.h"

#include <cstdio>
#include <set>
#include <string>
#include <string_view>

#include "testing/check.h"

using gps::commands::All;
using gps::commands::Command;
using gps::commands::State;
using gps::commands::TextOf;
using gps::commands::Verdict;
using gps::commands::WhyOff;
using gps::testing::Contains;

namespace {

// A document ready to run: everything on but Stop.
State Ready() {
  State s;
  s.engine_ready = true;
  s.empty = false;
  s.can_undo = true;
  s.can_redo = true;
  s.has_selection = s.has_box = s.by_hand = true;
  s.verdict = Verdict::kReady;
  return s;
}

bool Off(Command c, const State& s, std::string_view why) {
  const std::string said = WhyOff(c, s);
  if (!Contains(said, std::string(why))) {
    std::printf("   %s: said \"%s\"\n", std::string(TextOf(c).text).c_str(),
                said.c_str());
  }
  return Contains(said, std::string(why));
}

}  // namespace

int main() {
  std::puts("-- ready: all on but Stop");
  for (Command c : All()) {
    GPS_CHECK(WhyOff(c, Ready()).empty() == (c != Command::kStop));
  }

  std::puts("-- running: editing and playing off, Stop and Save as on");
  State s = Ready();
  s.running = true;
  for (Command c : {Command::kSave, Command::kUndo, Command::kDelete}) {
    GPS_CHECK(Off(c, s, "Stop the run to edit"));
  }
  for (Command c :
       {Command::kCopy, Command::kSelectAll, Command::kArrange,
        Command::kSavePicture, Command::kCopyLaunch, Command::kCopyLink}) {
    GPS_CHECK(WhyOff(c, s).empty());  // they change nothing
  }
  GPS_CHECK(Off(Command::kCloseTab, s, "Stop the run to close it"));
  for (Command c : {Command::kNew, Command::kOpen, Command::kImport}) {
    GPS_CHECK(WhyOff(c, s).empty());  // into a tab of their own
  }
  GPS_CHECK(Off(Command::kRun, s, "running already"));
  GPS_CHECK(Off(Command::kValidate, s, "running already"));
  GPS_CHECK(WhyOff(Command::kStop, s).empty() &&
            WhyOff(Command::kQuit, s).empty());

  std::puts("-- custom elements: the engine, one build at a time");
  s = Ready();
  s.building = true;
  GPS_CHECK(Off(Command::kNewElement, s, "being built") &&
            Off(Command::kBuildElement, s, "being built"));
  GPS_CHECK(WhyOff(Command::kRun, s).empty());  // a document is not held
  s.engine_ready = false;
  GPS_CHECK(Off(Command::kNewElement, s, "GStreamer is not ready"));

  std::puts("-- an element's tab: what is done to a pipeline is off");
  s = Ready();
  s.in_studio = true;
  s.running = true;  // a pipeline in another tab
  for (Command c : {Command::kSaveAs, Command::kSaveTemplate, Command::kExport,
                    Command::kDelete, Command::kValidate, Command::kRun,
                    Command::kFind, Command::kZoomIn}) {
    GPS_CHECK(Off(c, s, "go to a pipeline's tab"));
  }
  for (Command c : {Command::kSave, Command::kUndo, Command::kRedo,
                    Command::kCloseTab, Command::kStop, Command::kPalette,
                    Command::kTogglePane, Command::kNextTab}) {
    GPS_CHECK(WhyOff(c, s).empty());
  }

  std::puts("-- busy: editing and playing wait");
  s = Ready();
  s.busy = true;
  GPS_CHECK(Off(Command::kDelete, s, "at work") &&
            Off(Command::kRun, s, "at work"));
  GPS_CHECK(Off(Command::kCloseTab, s, "at work"));
  s.reading = true;  // that can be given up
  GPS_CHECK(WhyOff(Command::kCloseTab, s).empty());

  std::puts("-- Run: the engine, the check and its verdict, in this order");
  s = Ready();
  s.engine_ready = false;
  GPS_CHECK(Off(Command::kRun, s, "GStreamer is not ready") &&
            Off(Command::kImport, s, "GStreamer is not ready"));
  GPS_CHECK(WhyOff(Command::kOpen, s).empty());  // a file needs no engine
  s = Ready();
  s.validating = true;
  GPS_CHECK(Off(Command::kRun, s, "being checked") &&
            Off(Command::kValidate, s, "being checked"));
  s = Ready();
  s.empty = true;
  GPS_CHECK(Off(Command::kRun, s, "add an element first") &&
            Off(Command::kValidate, s, "add an element first") &&
            Off(Command::kSaveTemplate, s, "add an element first"));
  s = Ready();
  s.verdict = Verdict::kNone;
  GPS_CHECK(Off(Command::kRun, s, "press Check"));
  s.verdict = Verdict::kProblem;
  GPS_CHECK(Off(Command::kRun, s, "found a problem"));
  GPS_CHECK(Off(Command::kExport, s, "found a problem"));
  s.verdict = Verdict::kNone;
  GPS_CHECK(Off(Command::kExport, s, "press Check"));
  s.verdict = Verdict::kIncomplete;
  GPS_CHECK(Off(Command::kRun, s, "goes nowhere") &&
            WhyOff(Command::kExport, s).empty());
  s.verdict = Verdict::kPart;
  GPS_CHECK(Off(Command::kRun, s, "link a source to it"));
  GPS_CHECK(WhyOff(Command::kExport, s).empty());
  s.running = true;
  GPS_CHECK(Off(Command::kExport, s, "running"));
  s.running = false;
  GPS_CHECK(WhyOff(Command::kValidate, s).empty());

  std::puts("-- nothing to undo, redo, delete");
  s = Ready();
  s.can_undo = s.can_redo = s.has_selection = s.has_box = s.by_hand = false;
  GPS_CHECK(Off(Command::kUndo, s, "Nothing to undo") &&
            Off(Command::kRedo, s, "Nothing to redo") &&
            Off(Command::kDelete, s, "Nothing is selected") &&
            Off(Command::kDuplicate, s, "No element is selected") &&
            Off(Command::kCopy, s, "No element is selected") &&
            Off(Command::kArrange, s, "No box was moved"));

  std::puts("-- every command has a text; no key is used twice");
  std::set<std::string> keys;
  for (Command c : All()) {
    GPS_CHECK(!TextOf(c).text.empty());
    std::string_view rest = TextOf(c).keys;
    while (!rest.empty()) {
      const size_t cut = rest.find("; ");
      const std::string key(rest.substr(0, cut));
      GPS_CHECK(keys.insert(key).second);
      rest = cut == std::string_view::npos ? "" : rest.substr(cut + 2);
    }
  }
  return gps::testing::Finish("commands_test");
}
