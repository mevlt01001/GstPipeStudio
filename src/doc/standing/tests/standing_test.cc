// standing_test.cc – the word and the sentence of each state a pipeline is in.
// SPDX-License-Identifier: MIT
#include "doc/standing/standing.h"

#include <cstdio>
#include <string>

#include "commands/commands.h"
#include "engine/api/api.h"
#include "testing/check.h"

using gps::commands::Verdict;
using gps::doc::Facts;
using gps::doc::Standing;
using gps::doc::StandingOf;
using gps::doc::Tone;
using gps::testing::Contains;

int main() {
  Facts f;
  GPS_CHECK(Contains(StandingOf(f).sentence, "GStreamer is not ready"));
  f.state.engine_ready = true;
  GPS_CHECK_EQ(StandingOf(f).word, "");  // empty
  f.state.empty = false;
  GPS_CHECK_EQ(StandingOf(f).sentence, "Not checked yet: press Check.");
  GPS_CHECK(!StandingOf(f).check_first);
  f.held = true;  // from somewhere else
  GPS_CHECK(Contains(StandingOf(f).sentence, "New on this computer"));
  GPS_CHECK(StandingOf(f).check_first);
  f.held = false;

  std::puts("-- a check: at work, slow, and its answers");
  f.state.validating = true;
  GPS_CHECK(StandingOf(f).word == "Checking…" && StandingOf(f).can_cancel);
  f.slow_start = true;
  GPS_CHECK(Contains(StandingOf(f).sentence, "loads a model"));
  f.slow_start = f.state.validating = false;
  f.state.verdict = Verdict::kReady;
  Standing s = StandingOf(f);
  GPS_CHECK(s.tone == Tone::kGood && s.word == "Checked");
  GPS_CHECK_EQ(s.sentence, "Every link agrees on a format. Ready to run.");
  f.problems = {{"", "Nothing came from cam in 3 s.", "", false}};
  GPS_CHECK_EQ(StandingOf(f).sentence,
               "Ready to run. Nothing came from cam in 3 s.");
  f.state.verdict = Verdict::kPart;
  f.problems = {{"", "This is a part: q.sink is free.", "", false}};
  GPS_CHECK(StandingOf(f).word == "A part" &&
            StandingOf(f).sentence == "This is a part: q.sink is free.");
  f.state.verdict = Verdict::kIncomplete;
  f.problems = {{"cam", "Its output goes nowhere.", "", false}};
  s = StandingOf(f);
  GPS_CHECK(s.tone == Tone::kWarning && s.word == "Not finished");
  GPS_CHECK_EQ(s.sentence, "Not finished. cam: Its output goes nowhere.");
  f.state.verdict = Verdict::kProblem;
  f.problems = {{"scale", "Cannot be linked.", ""}};
  s = StandingOf(f);
  GPS_CHECK(s.tone == Tone::kError && s.word == "1 problem");
  GPS_CHECK_EQ(s.sentence, "1 problem: scale: Cannot be linked.");
  f.problems.push_back({"mix", "Is not installed.", ""});
  s = StandingOf(f);
  GPS_CHECK(s.word == "2 problems" && Contains(s.sentence, "the first: scale"));

  std::puts("-- a run: its time, its end, and an end nobody asked for");
  f.problems.clear();
  f.state.verdict = Verdict::kReady;
  f.state.running = true;
  f.running_ms = 42900;
  s = StandingOf(f);
  GPS_CHECK(s.tone == Tone::kLive && s.word == "Running 0:42");
  f.stopping = true;
  GPS_CHECK_EQ(StandingOf(f).word, "Stopping…");
  f.stopping = false;
  f.state.running = false;
  f.ended = {gps::engine::RunResult::End::kInterrupted, "", "", 65000};
  GPS_CHECK(Contains(StandingOf(f).sentence, "Stopped after 1:05"));
  f.problems = {{"cam", "It is gone.", ""}};
  GPS_CHECK(StandingOf(f).tone == Tone::kError);

  std::puts("-- other work goes first, and can be ended");
  f.work = "Exporting";
  s = StandingOf(f);
  GPS_CHECK(s.sentence == "Exporting…" && s.can_cancel);
  GPS_CHECK_EQ(gps::doc::ClockOf(3909000), "1:05:09");

  std::puts("-- an element of one's own: built, wrong, not looked at, right");
  gps::doc::ElementFacts e;
  GPS_CHECK(StandingOf(e).tone == Tone::kGood);
  e.warnings = 1;
  e.first = "unused\nvariable";
  GPS_CHECK_EQ(StandingOf(e).sentence, "unused variable");
  e.unchecked = "There is no compiler.";
  GPS_CHECK(Contains(StandingOf(e).sentence, "not checked. There is no"));
  e.checking = true;
  GPS_CHECK_EQ(StandingOf(e).word, "Checking…");
  e.errors = 2;
  GPS_CHECK(Contains(StandingOf(e).sentence, "2 problems, the first: unused"));
  e.building = true;
  GPS_CHECK(StandingOf(e).can_cancel);
  return gps::testing::Finish("standing_test");
}
