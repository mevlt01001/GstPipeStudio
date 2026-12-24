// problems.cc – see problems.h.
// SPDX-License-Identifier: MIT
#include "doc/problems/problems.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/capswords/capswords.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

using Status = engine::Report::Status;

// A sentence: a big letter first, a full stop last.
std::string Sentence(std::string text) {
  if (text.empty()) return text;
  text[0] =
      static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
  const char last = text.back();
  if (last != '.' && last != '!' && last != '?' && last != ')') text += '.';
  return text;
}

// "[A] and [B]" of the engine's reason: what each side can carry.
std::optional<std::pair<std::string, std::string>> BothCaps(
    const std::string& reason) {
  const std::size_t open = reason.find('[');
  const std::size_t middle = reason.find("] and [");
  if (open == std::string::npos || middle == std::string::npos ||
      reason.back() != ']') {
    return std::nullopt;
  }
  const std::size_t second = middle + 7;
  return std::pair(reason.substr(open + 1, middle - open - 1),
                   reason.substr(second, reason.size() - second - 1));
}

// "raw video", when the caps are of one kind.
std::string KindOf(const std::string& caps) {
  const model::CapsWords words = model::WordsOf(caps);
  if (words.all.empty()) return "";
  std::string what = words.all.front().second;
  if (what.starts_with("Raw ") || what == "Text") {
    what[0] =
        static_cast<char>(std::tolower(static_cast<unsigned char>(what[0])));
  }
  return what;
}

Problem Refused(const engine::LinkRefusal& link) {
  Problem p;
  p.element = link.src.element;
  const std::string to = link.sink.element;
  p.text = "Cannot be linked to " + to + ". ";
  if (const auto caps = BothCaps(link.reason)) {
    const std::string gives = KindOf(caps->first);
    const std::string takes = KindOf(caps->second);
    if (!gives.empty() && !takes.empty() && gives != takes) {
      p.text += "It gives " + gives + ", " + to + " takes " + takes + ".";
    } else {
      p.text += "Both carry " + (gives.empty() ? "the same" : gives) +
                ", but in no form that fits both: something that changes it "
                "goes between them.";
    }
    p.more = link.reason;
  } else {
    p.text += Sentence(link.reason);
  }
  return p;
}

bool SameThing(const Problem& a, const Problem& b) {
  return a.element == b.element && (a.text == b.text || a.more == b.text);
}

}  // namespace

std::string Problem::Line() const {
  std::string line = element.empty() ? text : element + ": " + text;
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

  if (r.status == Status::kError) {
    add({r.error_element, Sentence(r.message), ""});
  }
  std::set<std::string> told;  // what the engine says of a link or a pad below
  for (const engine::LinkRefusal& link : r.refused) {
    add(Refused(link));
    told.insert(link.src.element);
    told.insert(link.sink.element);
  }
  for (const model::SrcPadKey& pad : r.missing) {
    add({pad.element,
         "Never made its output " + model::PadText(pad) +
             ", which something is linked to. Its input may have no such part.",
         ""});
    told.insert(pad.element);
  }
  if (r.status != Status::kOk && found.empty()) {
    add({r.error_element, Sentence(r.message), ""});
  }
  for (const engine::Diagnostic& d : r.diagnostics) {
    if (d.pad.empty() || !told.contains(d.element)) {
      add({d.element, Sentence(d.message), "", d.is_error});
    }
  }

  if (found.empty()) {
    for (const engine::PadReport& p : r.pads) {
      if (p.linked) continue;
      add({p.element,
           p.is_src ? "Its output goes nowhere. Click the + beside it to "
                      "choose what comes next."
                    : "Nothing comes in here. Drag the output of another "
                      "element to it.",
           "", false});
    }
    if (r.pads.empty() && !r.message.empty()) {
      add({"", Sentence(r.message), "", false});
    }
  }
  for (const std::string& element : validation.left) {
    add({element, "Left out of the check: no source leads to it.", "", false});
  }
  return found;
}

std::optional<Problem> ProblemOf(const engine::RunResult& ended) {
  using End = engine::RunResult::End;
  if (ended.end == End::kEos || ended.end == End::kInterrupted) {
    return std::nullopt;
  }
  return Problem{ended.element,
                 ended.message.empty() ? "The run ended, and nothing says why."
                                       : Sentence(ended.message),
                 ""};
}

int ErrorsIn(const std::vector<Problem>& problems) {
  return static_cast<int>(std::ranges::count_if(
      problems, [](const Problem& p) { return p.is_error; }));
}

}  // namespace gps::doc
