// standing.cc – see standing.h.
// SPDX-License-Identifier: MIT
#include "doc/standing/standing.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "commands/commands.h"
#include "doc/problems/problems.h"
#include "engine/api/api.h"

namespace gps::doc {
namespace {

using commands::Verdict;
using End = engine::RunResult::End;

std::string OneLine(std::string text) {
  std::ranges::replace(text, '\n', ' ');
  return text;
}

std::string Count(int problems) {
  return std::to_string(problems) + (problems == 1 ? " problem" : " problems");
}

// The first of them that is an error, or that is not.
std::string FirstLine(const Facts& facts, bool error) {
  for (const Problem& p : facts.problems) {
    if (p.is_error == error) return p.Line();
  }
  return "";
}

}  // namespace

std::string ClockOf(double ms) {
  const auto all = static_cast<std::int64_t>(ms / 1000);
  const auto hours = static_cast<int>(all / 3600);
  const auto minutes = static_cast<int>(all / 60 % 60);
  const auto seconds = static_cast<int>(all % 60);
  char text[32];
  if (hours > 0) {
    std::snprintf(text, sizeof text, "%d:%02d:%02d", hours, minutes, seconds);
  } else {
    std::snprintf(text, sizeof text, "%d:%02d", minutes, seconds);
  }
  return text;
}

Standing StandingOf(const Facts& facts) {
  const commands::State& s = facts.state;
  if (!s.engine_ready) {
    if (!facts.work.empty()) return {Tone::kQuiet, "", facts.work + "…"};
    return {Tone::kWarning, "", "GStreamer is not ready."};
  }
  if (s.running && facts.stopping) {
    return {Tone::kQuiet, "Stopping…",
            "Stopping: what it writes is finished first. Press Stop again to "
            "cut it off."};
  }
  if (s.running) {
    return {Tone::kLive, "Running " + ClockOf(facts.running_ms),
            "Playing. Stop it to change the pipeline."};
  }
  if (!facts.work.empty()) {
    return {Tone::kQuiet, facts.work + "…", facts.work + "…", true};
  }
  if (s.validating) {
    return {Tone::kQuiet, "Checking…",
            facts.slow_start
                ? "Still checking: an element is starting up. One that loads "
                  "a model can take minutes the first time."
                : "Checking…",
            true};
  }
  if (s.empty) {
    return {Tone::kQuiet, "", "Nothing here yet: add an element to begin."};
  }
  if (const int errors = ErrorsIn(facts.problems); errors > 0) {
    return {Tone::kError, Count(errors),
            Count(errors) + (errors == 1 ? ": " : ", the first: ") +
                FirstLine(facts, true)};
  }
  if (s.busy) return {Tone::kQuiet, "", "Working…"};
  if (facts.ended) {
    const std::string after = ClockOf(facts.ended->ms);
    return {Tone::kGood, "Checked",
            (facts.ended->end == End::kEos ? "Played to its end in "
                                           : "Stopped after ") +
                after + ". The numbers stay until the pipeline changes."};
  }
  switch (s.verdict) {
    case Verdict::kReady: {
      const std::string note = FirstLine(facts, false);
      return {Tone::kGood, "Checked",
              note.empty() ? "Every link agrees on a format. Ready to run."
                           : "Ready to run. " + note};
    }
    case Verdict::kPart:
      return {Tone::kQuiet, "A part", FirstLine(facts, false)};
    case Verdict::kIncomplete:
      return {Tone::kWarning, "Not finished",
              "Not finished. " + FirstLine(facts, false)};
    case Verdict::kProblem:
    case Verdict::kNone:
      break;
  }
  if (facts.held) {
    return {.word = "Not checked",
            .sentence = "New on this computer: look it over, then press Check.",
            .check_first = true};
  }
  return {Tone::kQuiet, "Not checked", "Not checked yet: press Check."};
}

Standing StandingOf(const ElementFacts& facts) {
  if (facts.building) {
    return {Tone::kQuiet, "Building…", "Building it…", true};
  }
  if (facts.errors > 0) {
    return {Tone::kError, Count(facts.errors),
            Count(facts.errors) + (facts.errors == 1 ? ": " : ", the first: ") +
                OneLine(facts.first)};
  }
  if (facts.checking) return {Tone::kQuiet, "Checking…", "Checking its C++…"};
  if (!facts.unchecked.empty()) {
    return {Tone::kWarning, "Not checked",
            "Its C++ is not checked. " + OneLine(facts.unchecked)};
  }
  if (facts.warnings > 0) {
    return {Tone::kWarning, "Checked", OneLine(facts.first)};
  }
  return {Tone::kGood, "Checked", "No problems. Ready to build."};
}

}  // namespace gps::doc
