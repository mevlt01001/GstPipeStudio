// handoff.cc – see handoff.h.
// SPDX-License-Identifier: MIT
#include "ai/handoff/handoff.h"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "os/process/process.h"

namespace gps::ai {
namespace {

constexpr std::size_t kTroubles = 5;
constexpr std::size_t kLetters = 300;  // of one trouble
constexpr int kAskMs = 2000;

// In one line, and not longer than is read: a file's own words may be in it.
std::string Short(std::string text) {
  std::ranges::replace_if(
      text, [](unsigned char c) { return c < ' ' || c == 0x7F; }, ' ');
  if (text.size() <= kLetters) return text;
  std::size_t end = kLetters;
  while ((text[end] & 0xC0) == 0x80) --end;  // not inside a character
  return text.substr(0, end) + "…";
}

std::string Escaped(const std::string& text) {
  const char* const digits = "0123456789ABCDEF";
  std::string out;
  for (const char letter : text) {
    const auto c = static_cast<unsigned char>(letter);
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += letter;
    } else {
      out += '%';
      out += digits[c >> 4];
      out += digits[c & 15];
    }
  }
  return out;
}

}  // namespace

const char* const kAppClient = "claude-code";
const char* const kAppName = "Claude";

std::string QuestionOf(const std::vector<Trouble>& troubles,
                       const std::string& language) {
  std::string question;
  if (troubles.empty()) {
    question =
        "My pipeline is open in GstPipeStudio. Look at it with the "
        "gstpipestudio tools and tell me in a few plain words what it does. "
        "Then ask me what I want to do with it.";
  } else {
    question =
        "My pipeline is open in GstPipeStudio, and it does not work. The "
        "studio says:\n";
    for (std::size_t i = 0; i < troubles.size() && i < kTroubles; ++i) {
      const Trouble& t = troubles[i];
      question += "- " +
                  Short(t.where.empty() ? t.what : t.where + ": " + t.what) +
                  "\n";
    }
    question +=
        "\nFind the cause with the gstpipestudio tools, put it right in the "
        "open pipeline and check it again. Do not save it, I do that. Then "
        "tell me in a few plain words what was wrong.";
  }
  return language.empty() ? question
                          : question + " Answer in " + language + ".";
}

bool AppIsHere() {
  const std::string asked = os::FindProgram("xdg-mime");
  std::array<int, 2> ends{};
  if (asked.empty() || pipe(ends.data()) != 0) return false;
  auto started = os::Process::Start(
      {{asked, "query", "default", "x-scheme-handler/claude"},
       {},
       -1,
       ends[1]});
  close(ends[1]);
  auto* process = std::get_if<std::unique_ptr<os::Process>>(&started);
  std::array<char, 256> said{};
  const bool here = process != nullptr && (*process)->WaitExit(kAskMs) &&
                    read(ends[0], said.data(), said.size()) > 0 &&
                    said[0] != '\n';
  close(ends[0]);
  return here;
}

std::string AppAddress(const std::string& question) {
  return "claude://code/new?q=" + Escaped(question);
}

}  // namespace gps::ai
