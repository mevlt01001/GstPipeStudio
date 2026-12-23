// printer.cc – see tree.h: a syntax tree written back as a script.
// SPDX-License-Identifier: MIT

#include <cstddef>
#include <string>
#include <vector>

#include "forge/script/tree.h"

namespace gps::forge::script {
namespace {

// How tightly an expression holds together; a part that holds less tightly
// than its place needs gets brackets.
int Strength(const Expr& e) {
  switch (e.kind) {
    case Expr::Kind::kBinary:
      if (e.text == "or") return 1;
      if (e.text == "and") return 2;
      if (e.text == "+" || e.text == "-") return 5;
      if (e.text == "*" || e.text == "/" || e.text == "//" || e.text == "%") {
        return 6;
      }
      return 4;  // a comparison
    case Expr::Kind::kUnary:
      return e.text == "not" ? 3 : 7;
    case Expr::Kind::kMember:
    case Expr::Kind::kCall:
    case Expr::Kind::kIndex:
      return 8;
    default:
      return 9;
  }
}

std::string Quoted(const std::string& text) {
  std::string out = "\"";
  for (char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else {
      out += c;
    }
  }
  return out + "\"";
}

std::string Value(const Expr& e);

std::string Part(const Expr& e, int needs) {
  const std::string text = Value(e);
  return Strength(e) < needs ? "(" + text + ")" : text;
}

std::string Value(const Expr& e) {
  switch (e.kind) {
    case Expr::Kind::kNumber:
    case Expr::Kind::kName:
    case Expr::Kind::kBool:
      return e.text;
    case Expr::Kind::kString:
      return Quoted(e.text);
    case Expr::Kind::kMember:
      return Part(*e.args[0], 8) + "." + e.text;
    case Expr::Kind::kCall: {
      std::string text = Part(*e.args[0], 8) + "(";
      for (size_t i = 1; i < e.args.size(); ++i) {
        text += (i > 1 ? ", " : "") + Value(*e.args[i]);
      }
      return text + ")";
    }
    case Expr::Kind::kIndex:
      return Part(*e.args[0], 8) + "[" + Value(*e.args[1]) + "]";
    case Expr::Kind::kList: {
      std::string text;
      for (const auto& a : e.args) {
        text += (text.empty() ? "" : ", ") + Value(*a);
      }
      return "[" + text + "]";
    }
    case Expr::Kind::kUnary:
      return e.text == "not" ? "not " + Part(*e.args[0], 3)
                             : "-" + Part(*e.args[0], 7);
    case Expr::Kind::kBinary: {
      const int strength = Strength(e);
      const bool compare = strength == 4;
      return Part(*e.args[0], compare ? 5 : strength) + " " + e.text + " " +
             Part(*e.args[1], strength + 1);
    }
  }
  return "";
}

std::string Note(const std::string& text) {
  return text.empty() ? "#" : "# " + text;
}

void Lines(const std::vector<Stmt>& body, int depth, std::string& out);

void Line(const Stmt& s, int depth, std::string& out) {
  const std::string pad(4 * depth, ' ');
  const std::string after = s.note.empty() ? "" : "  " + Note(s.note);
  switch (s.kind) {
    case Stmt::Kind::kAssign:
      out += pad + Value(*s.target) + " " + s.op + " " + Value(*s.value) +
             after + "\n";
      return;
    case Stmt::Kind::kExpr:
      out += pad + Value(*s.value) + after + "\n";
      return;
    case Stmt::Kind::kIf:
      for (size_t i = 0; i < s.blocks.size(); ++i) {
        if (i < s.conditions.size()) {
          out += pad + (i == 0 ? "if " : "elif ") + Value(*s.conditions[i]) +
                 ":" + (i == 0 ? after : "") + "\n";
        } else {
          out += pad + "else:\n";
        }
        Lines(s.blocks[i], depth + 1, out);
      }
      return;
    case Stmt::Kind::kFor:
      out +=
          pad + "for " + s.op + " in " + Value(*s.value) + ":" + after + "\n";
      Lines(s.blocks[0], depth + 1, out);
      return;
    case Stmt::Kind::kWhile:
      out += pad + "while " + Value(*s.value) + ":" + after + "\n";
      Lines(s.blocks[0], depth + 1, out);
      return;
    case Stmt::Kind::kCpp:
      out += pad + "cpp:" + after + "\n";
      for (const std::string& line : s.lines) {
        out += line.empty() ? "\n" : pad + "    " + line + "\n";
      }
      return;
    case Stmt::Kind::kNote:
      out += pad + Note(s.op) + "\n";
      return;
    case Stmt::Kind::kPass:
      out += pad + "pass" + after + "\n";
      return;
    case Stmt::Kind::kDrop:
      out += pad + "drop" + after + "\n";
      return;
    case Stmt::Kind::kStop:
      out += pad + "stop" + after + "\n";
      return;
    case Stmt::Kind::kBreak:
      out += pad + "break" + after + "\n";
      return;
    case Stmt::Kind::kContinue:
      out += pad + "continue" + after + "\n";
      return;
    case Stmt::Kind::kReturn:
      out += pad + "return" +
             (s.value == nullptr ? "" : " " + Value(*s.value)) + after + "\n";
      return;
  }
}

// A block that holds no statement is written `pass`: a block needs one.
void Lines(const std::vector<Stmt>& body, int depth, std::string& out) {
  bool any = false;
  for (const Stmt& s : body) {
    Line(s, depth, out);
    any = any || s.kind != Stmt::Kind::kNote;
  }
  if (!any) out += std::string(4 * depth, ' ') + "pass\n";
}

}  // namespace

std::string PrintValue(const Expr& value) { return Value(value); }

std::string PrintScript(const Tree& tree) {
  std::string out;
  for (size_t i = 0; i < tree.tops.size(); ++i) {
    const Top& t = tree.tops[i];
    const bool kept = t.kind == Top::Kind::kKept;
    if (i > 0 && !(kept && tree.tops[i - 1].kind == Top::Kind::kKept)) {
      out += "\n";
    }
    for (const std::string& note : t.notes) out += Note(note) + "\n";
    const std::string after =
        (t.note.empty() ? "" : "  " + Note(t.note)) + "\n";
    if (kept) {
      out += t.name + " = " + Value(*t.value) + after;
      continue;
    }
    std::string params;
    for (const std::string& p : t.params) {
      params += (params.empty() ? "" : ", ") + p;
    }
    out += (t.kind == Top::Kind::kHook ? "on " : "def ") + t.name + "(" +
           params + "):" + after;
    Lines(t.body, 1, out);
  }
  for (const std::string& note : tree.tail) out += Note(note) + "\n";
  return out;
}

}  // namespace gps::forge::script
