// lexer.cc – a script's words: names, numbers, strings, operators, and the
// indentation that makes its blocks, as Python's.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/script.h"
#include "forge/script/tree.h"

namespace gps::forge::script {

void Problem(std::vector<ScriptProblem>& problems, int line, int column,
             const char* severity, std::string message, std::string fix) {
  problems.push_back(
      {line, column, severity, std::move(message), std::move(fix)});
}

namespace {

bool IsNameStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

std::vector<std::string_view> Lines(std::string_view text) {
  std::vector<std::string_view> lines;
  size_t from = 0;
  while (from < text.size()) {
    size_t end = text.find('\n', from);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(from, end - from);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    lines.push_back(line);
    from = end + 1;
  }
  return lines;
}

int IndentOf(std::string_view line) {
  int n = 0;
  while (static_cast<size_t>(n) < line.size() && line[n] == ' ') ++n;
  return n;
}

bool Blank(std::string_view line) {
  for (char c : line) {
    if (c == '#') return true;
    if (c != ' ' && c != '\t') return false;
  }
  return true;
}

class Lexer {
 public:
  Lexer(std::string_view script, std::vector<ScriptProblem>& problems,
        std::vector<Comment>* comments)
      : lines_(Lines(script)), problems_(problems), comments_(comments) {}

  std::vector<Token> Run() {
    std::vector<int> indents{0};
    for (size_t i = 0; i < lines_.size(); ++i) {
      const std::string_view line = lines_[i];
      const int number = static_cast<int>(i) + 1;
      if (Blank(line)) {
        const size_t hash = line.find('#');
        if (hash != std::string_view::npos) {
          Keep(line, hash, number, true);
        }
        continue;
      }
      if (line.substr(0, line.find_first_not_of(" \t")).find('\t') !=
          std::string_view::npos) {
        Problem(problems_, number, 1, "error",
                "a tab in the indentation: indent with spaces only");
        continue;
      }
      const int indent = IndentOf(line);
      if (indent > indents.back()) {
        indents.push_back(indent);
        Add(TokenKind::kIndent, "", number, 1);
      }
      while (indent < indents.back()) {
        indents.pop_back();
        Add(TokenKind::kDedent, "", number, 1);
      }
      if (indent != indents.back()) {
        Problem(problems_, number, indent + 1, "error",
                "this line's indentation matches no block above it",
                "line it up with the block it belongs to");
        indents.push_back(indent);
        Add(TokenKind::kIndent, "", number, 1);
      }
      Words(line, number);
      Add(TokenKind::kNewline, "", number, static_cast<int>(line.size()) + 1);
      if (EndsWithCppColon()) i = Raw(i, indent);
    }
    for (size_t k = 1; k < indents.size(); ++k) {
      Add(TokenKind::kDedent, "", static_cast<int>(lines_.size()) + 1, 1);
    }
    Add(TokenKind::kEnd, "", static_cast<int>(lines_.size()) + 1, 1);
    return std::move(tokens_);
  }

 private:
  void Keep(std::string_view line, size_t hash, int number, bool alone) {
    if (comments_ == nullptr) return;
    std::string_view text = line.substr(hash + 1);
    if (!text.empty() && text[0] == ' ') text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
      text.remove_suffix(1);
    }
    comments_->push_back(
        {number, static_cast<int>(hash) + 1, std::string(text), alone});
  }

  void Add(TokenKind kind, std::string text, int line, int column) {
    tokens_.push_back({kind, std::move(text), line, column});
  }

  // A line's tokens: "cpp" ":" and its newline.
  bool EndsWithCppColon() const {
    const size_t n = tokens_.size();
    return n >= 3 && tokens_[n - 1].kind == TokenKind::kNewline &&
           tokens_[n - 2].kind == TokenKind::kOp &&
           tokens_[n - 2].text == ":" &&
           tokens_[n - 3].kind == TokenKind::kName &&
           tokens_[n - 3].text == "cpp" &&
           (n == 3 || tokens_[n - 4].kind != TokenKind::kName);
  }

  // The lines under "cpp:", more indented than it, kept as they are.
  size_t Raw(size_t at, int indent) {
    size_t last = at;
    int least = -1;
    for (size_t j = at + 1; j < lines_.size(); ++j) {
      const std::string_view line = lines_[j];
      if (line.find_first_not_of(' ') == std::string_view::npos) continue;
      if (IndentOf(line) <= indent) break;
      last = j;
      least = least < 0 ? IndentOf(line) : std::min(least, IndentOf(line));
    }
    if (least < 0) return at;  // nothing under it: the parser says so
    std::string text;
    for (size_t j = at + 1; j <= last; ++j) {
      const std::string_view line = lines_[j];
      if (static_cast<int>(line.size()) > least) text += line.substr(least);
      text += '\n';
    }
    Add(TokenKind::kRaw, std::move(text), static_cast<int>(at) + 2, least + 1);
    Add(TokenKind::kNewline, "", static_cast<int>(last) + 1, 1);
    return last;
  }

  void Words(std::string_view line, int number) {
    size_t i = 0;
    while (i < line.size()) {
      const char c = line[i];
      const int column = static_cast<int>(i) + 1;
      if (c == ' ') {
        ++i;
      } else if (c == '#') {
        Keep(line, i, number, false);
        return;
      } else if (IsNameStart(c)) {
        size_t j = i;
        while (j < line.size() && (IsNameStart(line[j]) || IsDigit(line[j]))) {
          ++j;
        }
        Add(TokenKind::kName, std::string(line.substr(i, j - i)), number,
            column);
        i = j;
      } else if (IsDigit(c) ||
                 (c == '.' && i + 1 < line.size() && IsDigit(line[i + 1]))) {
        i = Number(line, i, number);
      } else if (c == '"' || c == '\'') {
        i = String(line, i, number);
      } else {
        static constexpr std::string_view kTwo[]{
            "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "//"};
        static constexpr std::string_view kOne = "+-*/%<>=()[],.:";
        std::string_view two = line.substr(i, 2);
        bool found = false;
        for (std::string_view t : kTwo) {
          if (two == t) {
            Add(TokenKind::kOp, std::string(t), number, column);
            i += 2;
            found = true;
            break;
          }
        }
        if (found) continue;
        if (kOne.find(c) != std::string_view::npos) {
          Add(TokenKind::kOp, std::string(1, c), number, column);
        } else {
          Problem(problems_, number, column, "error",
                  std::string("the character '") + c + "' means nothing here");
        }
        ++i;
      }
    }
  }

  size_t Number(std::string_view line, size_t i, int number) {
    size_t j = i;
    bool point = false, exponent = false;
    while (j < line.size()) {
      const char c = line[j];
      if (IsDigit(c) || c == '_') {
        ++j;
      } else if (c == '.' && !point && !exponent) {
        point = true;
        ++j;
      } else if ((c == 'e' || c == 'E') && !exponent) {
        exponent = true;
        ++j;
        if (j < line.size() && (line[j] == '+' || line[j] == '-')) ++j;
      } else {
        break;
      }
    }
    std::string text;
    for (char c : line.substr(i, j - i)) {
      if (c != '_') text += c;
    }
    if (j < line.size() && IsNameStart(line[j])) {
      Problem(problems_, number, static_cast<int>(j) + 1, "error",
              "a number cannot run into a name",
              "put a space or an operator between them");
    }
    Add(TokenKind::kNumber, std::move(text), number, static_cast<int>(i) + 1);
    return j;
  }

  size_t String(std::string_view line, size_t i, int number) {
    const char quote = line[i];
    std::string value;
    size_t j = i + 1;
    while (j < line.size() && line[j] != quote) {
      if (line[j] == '\\' && j + 1 < line.size()) {
        const char e = line[j + 1];
        value += e == 'n' ? '\n' : e == 't' ? '\t' : e;
        j += 2;
      } else {
        value += line[j++];
      }
    }
    if (j >= line.size()) {
      Problem(problems_, number, static_cast<int>(i) + 1, "error",
              "this text has no closing quote", std::string(1, quote));
    }
    Add(TokenKind::kString, std::move(value), number, static_cast<int>(i) + 1);
    return j + 1;
  }

  std::vector<std::string_view> lines_;
  std::vector<ScriptProblem>& problems_;
  std::vector<Comment>* comments_;
  std::vector<Token> tokens_;
};

}  // namespace

std::vector<Token> Lex(std::string_view script,
                       std::vector<ScriptProblem>& problems,
                       std::vector<Comment>* comments) {
  return Lexer(script, problems, comments).Run();
}

}  // namespace gps::forge::script
