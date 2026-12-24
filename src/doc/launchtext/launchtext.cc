// launchtext.cc – see launchtext.h.
// SPDX-License-Identifier: MIT
#include "doc/launchtext/launchtext.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace gps::doc {
namespace {

bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string Trimmed(std::string_view text) {
  while (!text.empty() && Space(text.front())) text.remove_prefix(1);
  while (!text.empty() && Space(text.back())) text.remove_suffix(1);
  return std::string(text);
}

// A "\" that ends a line, with the spaces a copy may have left behind it: the
// next line goes on.
std::string Unfolded(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    std::size_t end = i + 1;
    while (end < text.size() && Space(text[end]) && text[end] != '\n') ++end;
    if (text[i] == '\\' && end < text.size() && text[end] == '\n') {
      out += ' ';
      i = end;
    } else {
      out += text[i];
    }
  }
  return out;
}

struct Word {
  std::size_t at = 0;    // where it begins
  std::string text;      // as the command gets it
  bool as_typed = true;  // it has no quotes and no backslashes
};

// Whether the shell's command ends here: at a |, ; or & on its own, or where
// output goes elsewhere (> file, 2>&1).
bool EndsCommand(std::string_view text, std::size_t at, bool word_starts) {
  const auto alone = [&](std::size_t next) {
    return word_starts || next >= text.size() || Space(text[next]);
  };
  const char c = text[at];
  if (c == '|' || c == ';' || c == '&') return alone(at + 1);
  if (!word_starts) return false;
  while (at < text.size() && text[at] >= '0' && text[at] <= '9') ++at;
  return at < text.size() && (text[at] == '>' || text[at] == '<');
}

std::vector<Word> ShellWords(std::string_view text) {
  std::vector<Word> words;
  std::size_t i = 0;
  while (true) {
    while (i < text.size() && Space(text[i])) ++i;
    if (i >= text.size() || EndsCommand(text, i, true)) return words;
    Word word;
    word.at = i;
    char quote = 0;
    for (; i < text.size() && (quote || !Space(text[i])); ++i) {
      const char c = text[i];
      if (!quote && EndsCommand(text, i, false)) {
        words.push_back(word);
        return words;
      }
      if (quote ? c == quote : c == '\'' || c == '"') {
        quote = quote ? '\0' : c;
        word.as_typed = false;
      } else if (c == '\\' && quote != '\'' && i + 1 < text.size() &&
                 (!quote || std::string_view("$`\"\\").find(text[i + 1]) !=
                                std::string_view::npos)) {
        word.text += text[++i];
        word.as_typed = false;
      } else {
        word.text += c;
      }
    }
    words.push_back(word);
  }
}

// What gst-launch-1.0 makes of its arguments: one description, a backslash
// before every space that stands in no quotes.
std::string Description(const std::vector<Word>& words, std::size_t from) {
  std::string out;
  for (std::size_t w = from; w < words.size(); ++w) {
    if (!out.empty()) out += ' ';
    bool quoted = false;
    const std::string& text = words[w].text;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] == '"' && (!quoted || text[i - 1] != '\\')) quoted = !quoted;
      if (text[i] == ' ' && !quoted) out += '\\';
      out += text[i];
    }
  }
  return out;
}

bool IsAssignment(const Word& word) {  // VAR=value
  const std::size_t name = std::min(word.text.find('='), word.text.size());
  return name > 0 && name < word.text.size() &&
         !std::isdigit(static_cast<unsigned char>(word.text[0])) &&
         std::all_of(
             word.text.begin(),
             word.text.begin() + static_cast<std::ptrdiff_t>(name),
             [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

bool IsCommand(const Word& word) {
  const std::string_view name =
      std::string_view(word.text).substr(word.text.rfind('/') + 1);
  return name == "gst-launch-1.0" || name == "gst-launch";
}

bool IsFlag(const Word& word) {
  static constexpr std::array<std::string_view, 13> kFlags{
      "-v",           "--verbose", "-e",         "--eos-on-shutdown",
      "-q",           "--quiet",   "-m",         "-t",
      "--tags",       "-f",        "--no-fault", "--messages",
      "--no-position"};
  return std::ranges::find(kFlags, word.text) != kFlags.end();
}

bool HasLink(const std::vector<Word>& words, std::size_t from) {
  return std::any_of(words.begin() + static_cast<std::ptrdiff_t>(from),
                     words.end(),
                     [](const Word& w) { return w.as_typed && w.text == "!"; });
}

// Whether a description without the command's name was typed for a shell:
// GStreamer's own parser knows no single quotes and no quotes round a whole
// word, and needs no backslash before a bracket.
bool ForShell(std::string_view text, const std::vector<Word>& words) {
  return std::ranges::any_of(words, [&](const Word& w) {
    if (w.as_typed) return false;
    if (text[w.at] == '"' || text[w.at] == '\'') return true;
    std::size_t end = w.at;
    while (end < text.size() && !Space(text[end])) ++end;
    const std::string_view typed = text.substr(w.at, end - w.at);
    return typed.find("='") != std::string_view::npos ||
           typed.find("\\(") != std::string_view::npos ||
           typed.find("\\;") != std::string_view::npos;
  });
}

// Where the description begins, and whether the command's name was there.
struct Begin {
  std::size_t word = 0;
  bool command = false;
};
Begin BeginOf(const std::vector<Word>& words) {
  std::size_t at = 0;
  while (at < words.size() && IsAssignment(words[at])) ++at;
  if (at == words.size() || !IsCommand(words[at])) {
    // "name=value" alone is no assignment before something.
    return {HasLink(words, at) ? at : 0, false};
  }
  ++at;
  while (at < words.size() && IsFlag(words[at])) ++at;
  return {at, true};
}

}  // namespace

std::string NormalizeLaunch(const std::string& text) {
  const std::string typed = Trimmed(Unfolded(text));
  const std::vector<Word> words = ShellWords(typed);
  const Begin begin = BeginOf(words);
  if (begin.word >= words.size()) return "";
  if (begin.command || ForShell(typed, words)) {
    return Description(words, begin.word);
  }
  return typed.substr(words[begin.word].at);
}

bool LooksLikeLaunch(const std::string& text) {
  const std::string typed = Trimmed(Unfolded(text));
  if (typed.empty() || typed[0] == '[' || typed[0] == '#') return false;
  for (const std::string key : {"element ", "format="}) {  // an old .conf
    if (typed.starts_with(key) || typed.find("\n" + key) != std::string::npos) {
      return false;
    }
  }
  const std::vector<Word> words = ShellWords(typed);
  const Begin begin = BeginOf(words);
  return begin.command || HasLink(words, begin.word);
}

}  // namespace gps::doc
