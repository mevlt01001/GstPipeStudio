// problems.cc – see problems.h.
// SPDX-License-Identifier: MIT
#include "doc/problems/problems.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "os/packages/packages.h"

namespace gps::doc {
namespace {

using Status = engine::Report::Status;

// A sentence: a big letter first, a full stop last. One that begins with a
// name, the element's or that of one not installed, keeps it as it is.
std::string Sentence(std::string text, const std::string& element = "",
                     const std::vector<os::Absent>& absent = {}) {
  if (text.empty()) return text;
  const auto begins = [&text](const std::string& name) {
    return !name.empty() && text.starts_with(name + " ");
  };
  if (!begins(element) &&
      std::ranges::none_of(absent, begins, &os::Absent::element)) {
    text[0] =
        static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
  }
  const char last = text.back();
  if (last != '.' && last != '!' && last != '?' && last != ')') text += '.';
  return text;
}

Problem Refused(const engine::LinkRefusal& link) {
  const std::string& from = link.src.element;
  // The engine's own sentence tells of both sides when the formats are why.
  if (link.reason.starts_with(from + " ")) return {from, link.reason, ""};
  return {
      from,
      "Cannot be linked to " + link.sink.element + ". " + Sentence(link.reason),
      ""};
}

// The edit for what is wrong at this link.
std::optional<Remedy> RemedyAt(const engine::Report& r,
                               const model::SrcPadKey& src) {
  for (const engine::Diagnostic& d : r.diagnostics) {
    if (d.element != src.element || d.pad != model::PadText(src)) continue;
    if (auto remedy = RemedyOf(d)) return remedy;
  }
  return std::nullopt;
}

// One command for all that is not installed, if this says it of a part.
std::string CommandFor(const std::string& message,
                       const std::vector<os::Absent>& absent) {
  const bool one = std::ranges::any_of(absent, [&](const os::Absent& a) {
    return !a.command.empty() && os::Say({a}) == message;
  });
  return one ? os::InstallCommand(absent) : "";
}

bool SameThing(const Problem& a, const Problem& b) {
  return a.element == b.element && (a.text == b.text || a.more == b.text);
}

}  // namespace

std::string Problem::Line() const {
  const bool named = element.empty() || text.starts_with(element + " ");
  std::string line = named ? text : element + ": " + text;
  std::ranges::replace(line, '\n', ' ');
  return line;
}

std::vector<Problem> ProblemsOf(const Validation& validation) {
  const engine::Report& r = validation.report;
  std::vector<Problem> found;
  const auto add = [&found](Problem p) {
    if (std::ranges::none_of(
            found, [&p](const Problem& f) { return SameThing(f, p); })) {
      found.push_back(std::move(p));
    }
  };

  // A place in the pipeline says it already.
  const bool in_place =
      std::ranges::any_of(
          r.diagnostics,
          [&r](const auto& d) { return d.message == r.message; }) ||
      std::ranges::any_of(
          r.refused, [&r](const auto& l) { return l.reason == r.message; });
  if (r.status == Status::kError && r.absent.empty() && !in_place) {
    add({r.error_element, Sentence(r.message, r.error_element, r.absent), ""});
  }
  std::set<std::string> told;  // what the engine says of a link or a pad below
  for (const engine::LinkRefusal& link : r.refused) {
    Problem p = Refused(link);
    p.remedy = RemedyAt(r, link.src);
    p.pad = model::PadText(link.src);
    add(std::move(p));
    told.insert(link.src.element);
    told.insert(link.sink.element);
  }
  for (const model::SrcPadKey& pad : r.missing) {
    add({pad.element,
         "Never made " + model::SpokenName(pad) +
             ", which something is linked to. Its input may have no such part.",
         ""});
    told.insert(pad.element);
  }
  for (const engine::Diagnostic& d : r.diagnostics) {
    const auto same = std::ranges::find_if(found, [&d](const Problem& p) {
      return p.remedy && p.element == d.element && p.text == d.message;
    });
    if (same != found.end()) {  // of another output: one edit for both
      same->remedy = Together(same->remedy, RemedyOf(d));
      same->pad.clear();
    } else if (d.pad.empty() || !told.contains(d.element)) {
      add({d.element, Sentence(d.message, d.element, r.absent), "", d.is_error,
           RemedyOf(d), CommandFor(d.message, r.absent), d.pad});
    }
  }
  if (r.status != Status::kOk && ErrorsIn(found) == 0) {
    found.insert(
        found.begin(),
        {r.error_element, Sentence(r.message, r.error_element, r.absent), ""});
  }

  if (found.empty()) {
    if (!r.message.empty()) add({"", Sentence(r.message), "", false});
    for (const engine::PadReport& p : r.pads) {
      if (p.linked || r.part) continue;  // a part's message names them
      add({p.element,
           p.is_src ? "Its output goes nowhere. Click the + beside it to "
                      "choose what comes next."
                    : "Nothing comes in here. Drag the output of another "
                      "element to it.",
           "", false});
    }
  }
  for (const std::string& element : validation.left) {
    add({element, "Left out of the check: no source leads to it.", "", false});
  }
  return found;
}

std::optional<Problem> ProblemOf(const engine::RunResult& ended) {
  using End = engine::RunResult::End;
  const bool stopped = ended.end == End::kInterrupted;
  if (ended.end == End::kEos || (stopped && ended.message.empty())) {
    return std::nullopt;
  }
  return Problem{ended.element,
                 ended.message.empty()
                     ? "The run ended, and nothing says why."
                     : Sentence(ended.message, ended.element, ended.absent),
                 "",
                 !stopped,
                 std::nullopt,
                 os::InstallCommand(ended.absent)};
}

int ErrorsIn(const std::vector<Problem>& problems) {
  return static_cast<int>(std::ranges::count_if(
      problems, [](const Problem& p) { return p.is_error; }));
}

}  // namespace gps::doc
