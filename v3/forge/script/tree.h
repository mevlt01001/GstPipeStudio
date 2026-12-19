// tree.h – a script's words and its syntax tree, inside forge.script.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_SCRIPT_TREE_H_
#define GPS_V3_FORGE_SCRIPT_TREE_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "forge/script/script.h"
#include "forge/spec/spec.h"

namespace gps::forge::script {

enum class TokenKind {
  kName,
  kNumber,
  kString,
  kOp,
  kNewline,
  kIndent,
  kDedent,
  kRaw,  // the lines of a cpp: block, as written
  kEnd
};

struct Token {
  TokenKind kind = TokenKind::kEnd;
  std::string text;  // a string's value without its quotes
  int line = 0, column = 0;
};

// The script's words; what cannot be read becomes a problem and is skipped.
std::vector<Token> Lex(std::string_view script,
                       std::vector<ScriptProblem>& problems);

struct Expr {
  enum class Kind {
    kNumber,
    kString,
    kBool,
    kName,
    kMember,
    kCall,
    kUnary,
    kBinary
  };
  Kind kind = Kind::kNumber;
  std::string text;  // the number, the string, the name, the member, the op
  std::vector<std::unique_ptr<Expr>> args;  // unary: a; binary: a, b; member:
                                            // its object; call: callee, args
  int line = 0, column = 0;
};

struct Stmt {
  enum class Kind {
    kAssign,
    kExpr,
    kIf,
    kFor,
    kWhile,
    kPass,
    kDrop,
    kStop,
    kBreak,
    kContinue,
    kReturn,
    kCpp
  };
  Kind kind = Kind::kPass;
  std::string op;  // an assignment's "=", "+=" …; a for's variable
  std::unique_ptr<Expr> target, value;  // assign: target = value; expr and
                                        // while: value; for: in value
  std::vector<std::unique_ptr<Expr>> conditions;  // if, then each elif
  std::vector<std::vector<Stmt>> blocks;  // if: one per condition, then else;
                                          // for, while: one
  std::vector<std::string> lines;         // cpp: its lines, dedented
  int line = 0, column = 0;
};

struct Hook {
  std::string name, param;
  int line = 0, column = 0;
  std::vector<Stmt> body;
};

struct Tree {
  std::vector<Hook> hooks;
};

Tree Parse(const std::vector<Token>& tokens,
           std::vector<ScriptProblem>& problems);

// The tree checked, and its C++ when there is no error; problems: those
// already found.
CompiledScript Translate(const Spec& spec, const Tree& tree,
                         std::vector<ScriptProblem> problems);

void Problem(std::vector<ScriptProblem>& problems, int line, int column,
             const char* severity, std::string message, std::string fix = "");

}  // namespace gps::forge::script

#endif  // GPS_V3_FORGE_SCRIPT_TREE_H_
