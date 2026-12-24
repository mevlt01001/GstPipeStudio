// answer.cc – see answer.h.
// SPDX-License-Identifier: MIT
#include "doc/answer/answer.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/capswords/capswords.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"

namespace gps::doc {
namespace {

const std::string kGood = "✓ ", kBad = "✗ ";

// What fits in 80 columns, in the order the questions come: does it pass, who
// is slow, where is something lost, how late is it.
constexpr Metric kColumns[] = {Metric::kInputRate,  Metric::kOutputRate,
                               Metric::kProcessing, Metric::kWaiting,
                               Metric::kLost,       Metric::kDrop,
                               Metric::kAge};

// In characters, not bytes: "×" and "—" are one.
std::size_t Width(std::string_view text) {
  return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) {
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
  }));
}
std::string Room(std::size_t width, std::string_view text) {
  return std::string(width - std::min(width, Width(text)), ' ');
}

bool InName(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' ||
         c == '-';
}

// Whether the message says which element it is about. One that is called as an
// ordinary word is ("file") must come first: elsewhere it may be that word.
bool Names(const std::string& message, const std::string& element) {
  const bool word = std::ranges::all_of(element, [](char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
  });
  for (std::size_t at = message.find(element); at != std::string::npos;
       at = message.find(element, at + 1)) {
    const std::size_t end = at + element.size();
    if (at > 0 && (word || InName(message[at - 1]))) continue;
    if (end == message.size() || !InName(message[end])) return true;
  }
  return false;
}

std::string Problem(const std::string& element, const std::string& message) {
  return element.empty() || Names(message, element) ? message
                                                    : element + ": " + message;
}

std::vector<std::string> Problems(const engine::Report& r) {
  std::vector<std::string> all;
  for (const engine::Diagnostic& d : r.diagnostics) {
    if (d.is_error) all.push_back(Problem(d.element, d.message));
  }
  const bool told = std::ranges::any_of(all, [&r](const std::string& said) {
    return said.find(r.message) != std::string::npos;
  });
  if (r.status != engine::Report::Status::kOk && !told) {
    all.insert(all.begin(), Problem(r.error_element, r.message));
  }
  // The message tells of the first pad that never came.
  for (std::size_t i = 1; i < r.missing.size(); ++i) {
    all.push_back("the same with " + model::SpokenName(r.missing[i]));
  }
  return all;
}

std::string Format(const std::string& caps) {
  std::string out;
  for (const std::string& word : model::WordsOf(caps).brief) {
    out += (out.empty() ? "" : ", ") + word;
  }
  return out;
}

// "camera", and "tee_1.src_0" where it has several outputs.
std::string Output(const engine::PadReport& pad) {
  return pad.pad == "src" ? pad.element : pad.element + "." + pad.pad;
}

std::string Links(const engine::Report& r, const model::Plan& plan) {
  std::vector<std::pair<std::string, std::string>> rows;
  const auto add = [&rows](const engine::PadReport& pad,
                           const std::string& to) {
    rows.emplace_back(Output(pad) + " → " + to, Format(pad.caps));
  };
  for (const engine::PadReport& pad : r.pads) {
    if (!pad.is_src) continue;
    const auto link =
        std::ranges::find_if(plan.links, [&pad](const model::Plan::Link& l) {
          return l.src.element == pad.element &&
                 model::PadText(l.src) == pad.identity;
        });
    if (pad.linked && link != plan.links.end()) {
      add(pad, link->sink.element);
    } else if (pad.spare) {
      add(pad, "(not used)");
    } else if (pad.temporary_end) {
      add(pad, "(free)");
    }
  }
  std::size_t width = 0;
  bool known = false;
  for (const auto& [link, format] : rows) {
    width = std::max(width, Width(link));
    known = known || !format.empty();
  }
  if (!known) return "";
  std::string text = "\n";
  for (const auto& [link, format] : rows) {
    text += "\n  " + link + Room(width, link) + "   " +
            (format.empty() ? "nothing came yet" : format);
  }
  return text;
}

}  // namespace

std::string Said(const engine::Report& report, const model::Plan& plan) {
  const std::vector<std::string> problems = Problems(report);
  std::string text;
  if (problems.empty()) {
    if (!plan.elements.empty()) text = kGood;
    if (report.complete) {
      text += report.message.empty()
                  ? "Every link agrees on a format. Ready to run."
                  : "Ready to run. " + report.message;
    } else {
      text += !report.message.empty()
                  ? report.message
                  : "What is there fits together. To run it, link what is "
                    "still free.";
    }
  } else if (problems.size() == 1) {
    text = kBad + problems.front();
  } else {
    text = kBad + std::to_string(problems.size()) + " problems:";
    for (const std::string& p : problems) text += "\n  " + p;
  }
  return text + Links(report, plan);
}

std::string Said(const engine::RunResult& result) {
  using End = engine::RunResult::End;
  const std::string time = os::InWords(result.ms);
  switch (result.end) {
    case End::kEos:
      return kGood + "Played to its end in " + time + ".";
    case End::kInterrupted:
    case End::kTimeout: {
      const std::string stopped =
          "Stopped after " + time +
          (result.end == End::kTimeout ? ", when its time was up." : ".");
      if (result.message.empty()) return kGood + stopped;
      return kBad + stopped + " " + Problem(result.element, result.message);
    }
    case End::kError:
    case End::kRefused:
      break;
  }
  return kBad + Problem(result.element, result.message);
}

std::string Said(const engine::Explanation& explanation) {
  return explanation.what +
         (explanation.help.empty() ? "" : "\n" + explanation.help);
}

std::string Said(const Trend& trend) {
  const std::vector<Row>& rows = trend.rows();
  // By column: its title, its unit, then a cell for each element.
  std::vector<std::vector<std::string>> columns;
  columns.push_back({"", ""});
  for (const Row& row : rows) columns.back().push_back(row.element);
  for (const Metric metric : kColumns) {
    std::vector<std::string> cells{std::string(TitleOf(metric)),
                                   std::string(UnitOf(metric))};
    bool known = false;
    for (const Row& row : rows) {
      const double value = trend.Lately(row.element, metric);
      known = known || value >= 0;
      cells.push_back(Number(value));
    }
    if (known) columns.push_back(std::move(cells));
  }

  std::string text;
  for (std::size_t line = 0; line < rows.size() + 2; ++line) {
    if (line > 0) text += "\n";
    for (std::size_t c = 0; c < columns.size(); ++c) {
      std::size_t width = 0;
      for (const std::string& cell : columns[c]) {
        width = std::max(width, Width(cell));
      }
      const std::string& cell = columns[c][line];
      // Names to the left, numbers to the right.
      text +=
          c == 0 ? cell + Room(width, cell) : "  " + Room(width, cell) + cell;
    }
  }
  return text;
}

}  // namespace gps::doc
