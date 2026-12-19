// script.cc – see script.h: the script's way through the lexer, the parser
// and the translator, and how it is kept in its hole.
// SPDX-License-Identifier: MIT

#include "forge/script/script.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/tree.h"
#include "forge/spec/spec.h"

namespace gps::forge {
namespace {

constexpr std::string_view kMark = "//|";
constexpr std::string_view kIndent = "        ";
constexpr std::string_view kNote =
    "// The C++ below is made from the script above: change the script.";

std::vector<std::string_view> Lines(std::string_view text) {
  std::vector<std::string_view> lines;
  size_t from = 0;
  while (from < text.size()) {
    size_t end = text.find('\n', from);
    if (end == std::string_view::npos) end = text.size();
    lines.push_back(text.substr(from, end - from));
    from = end + 1;
  }
  return lines;
}

}  // namespace

bool CompiledScript::Ok() const {
  for (const ScriptProblem& p : problems) {
    if (p.severity == "error") return false;
  }
  return true;
}

CompiledScript CompileScript(const Spec& spec, std::string_view script) {
  std::vector<ScriptProblem> problems;
  const std::vector<script::Token> tokens = script::Lex(script, problems);
  const script::Tree tree = script::Parse(tokens, problems);
  return script::Translate(spec, tree, std::move(problems));
}

std::string StarterScript(const Spec& spec) {
  switch (Resolved(spec)) {
    case Archetype::kVideoFilter:
      return "on frame(f):\n    pass  # change f's pixels here\n";
    case Archetype::kTransform:
      return "on buffer(b):\n    pass  # b goes on as it came; `drop` drops "
             "it\n";
    case Archetype::kAudioFilter:
      return "on samples(a):\n    pass  # change a's samples here\n";
    case Archetype::kSink:
      return "on buffer(b):\n    pass  # b ends here: read it\n";
    case Archetype::kSource:
      return "on buffer(b):\n    pass  # b is a new buffer of zeros; `stop` "
             "ends the stream\n";
    default:
      return "";
  }
}

std::optional<std::string> ScriptIn(std::string_view hole) {
  std::optional<std::string> script;
  for (std::string_view line : Lines(hole)) {
    const size_t at = line.find_first_not_of(' ');
    if (at == std::string_view::npos ||
        line.substr(at, kMark.size()) != kMark) {
      break;
    }
    std::string_view text = line.substr(at + kMark.size());
    if (!text.empty() && text[0] == ' ') text.remove_prefix(1);
    if (!script) script.emplace();
    *script += std::string(text) + "\n";
  }
  return script;
}

std::string HoleWith(std::string_view script, const std::string& cpp) {
  std::string hole;
  for (std::string_view line : Lines(script)) {
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    hole += std::string(kIndent) + std::string(kMark) +
            (line.empty() ? "" : " " + std::string(line)) + "\n";
  }
  return hole + std::string(kIndent) + std::string(kNote) + "\n" + cpp;
}

int ScriptLineOf(const Spec& spec, std::string_view hole, int hole_line) {
  const auto script = ScriptIn(hole);
  if (!script || hole_line < 1) return 0;
  const int written = static_cast<int>(Lines(*script).size());
  if (hole_line <= written) return hole_line;
  const CompiledScript compiled = CompileScript(spec, *script);
  const int at = hole_line - written - 2;  // past the note
  if (at < 0 || at >= static_cast<int>(compiled.lines.size())) return 0;
  return compiled.lines[static_cast<size_t>(at)];
}

}  // namespace gps::forge
