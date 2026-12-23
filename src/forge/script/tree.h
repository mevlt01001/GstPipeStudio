// tree.h – a script's words and its syntax tree: inside forge.script, and the
// face the views of a script read and write it by (forge.blocks).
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

// A comment: "# text"; alone on its line, or after a line's words.
struct Comment {
  int line = 0, column = 0;
  std::string text;  // after the "#" and one space
  bool alone = false;
};

// The script's words; what cannot be read becomes a problem and is skipped.
// comments: where its comments go, when they are wanted.
std::vector<Token> Lex(std::string_view script,
                       std::vector<ScriptProblem>& problems,
                       std::vector<Comment>* comments = nullptr);

struct Expr {
  enum class Kind {
    kNumber,
    kString,
    kBool,
    kName,
    kMember,
    kCall,
    kIndex,  // seen[0]
    kList,   // [1, 2]
    kUnary,
    kBinary
  };
  Kind kind = Kind::kNumber;
  std::string text;  // the number, the string, the name, the member, the op
  std::vector<std::unique_ptr<Expr>> args;  // unary: a; binary: a, b; member:
                                            // its object; call: callee, args;
                                            // index: the list, the place;
                                            // list: its values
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
    kCpp,
    kNote  // a comment alone on its line: op holds its text
  };
  Kind kind = Kind::kPass;
  std::string op;  // an assignment's "=", "+=" …; a for's variable
  std::unique_ptr<Expr> target, value;  // assign: target = value; expr and
                                        // while: value; for: in value;
                                        // return: value, or nullptr
  std::vector<std::unique_ptr<Expr>> conditions;  // if, then each elif
  std::vector<std::vector<Stmt>> blocks;  // if: one per condition, then else;
                                          // for, while: one
  std::vector<std::string> lines;         // cpp: its lines, dedented
  std::string note;  // the comment after its (first) line; "" when none
  int line = 0, column = 0;
};

// What stands at the left edge.
struct Top {
  enum class Kind {
    kHook,      // on name(params[0]):
    kKept,      // name = value: kept from one buffer to the next
    kFunction,  // def name(params):
  };
  Kind kind = Kind::kHook;
  std::string name;
  std::vector<std::string> params;  // a hook's: one, or none
  std::unique_ptr<Expr> value;      // a kept one's first
  int line = 0, column = 0;
  std::vector<Stmt> body;
  std::vector<std::string> notes;  // the comments above it
  std::string note;                // the comment after its line
};

struct Tree {
  std::vector<Top> tops;
  std::vector<std::string> tail;  // comments below the last one
};

// comments: those Lex found; each is kept in the tree where it stands.
Tree Parse(const std::vector<Token>& tokens,
           std::vector<ScriptProblem>& problems,
           const std::vector<Comment>& comments = {});

// A script's tree with its comments; what cannot be read is in problems.
Tree ParseScript(std::string_view script, std::vector<ScriptProblem>& problems);
// The tree as a script: four spaces a level, one space around an operator,
// brackets only where they are needed; ParseScript reads back the same tree.
std::string PrintScript(const Tree& tree);
// One value as the script writes it.
std::string PrintValue(const Expr& value);

// The tree checked, and its C++ when there is no error; problems: those
// already found.
CompiledScript Translate(const Spec& spec, const Tree& tree,
                         std::vector<ScriptProblem> problems);

// The body uses this name; a cpp: block that has it in it does.
bool Uses(const std::vector<Stmt>& body, const std::string& name);
// What a function's parameter is, told by what its body asks of it.
enum class Role {
  kValue,
  kItem,    // the pixel or the sample of a loop
  kObject,  // a thing a detector found
  kGiven,   // what the hook is given: the frame, the audio, the buffer
  kList,    // several values under one name
};
Role RoleOf(const Tree& tree, const Top& function, const std::string& param,
            Archetype kind);

// clamp, print …: a function the language has.
bool IsFunction(std::string_view name);
// A list's own: `seen.append(1)`.
bool IsListMethod(std::string_view name);
// `f.pixel(x, y)`, `f.original(x, y)`: one pixel by its place.
bool IsPlace(const Expr& e);

void Problem(std::vector<ScriptProblem>& problems, int line, int column,
             const char* severity, std::string message, std::string fix = "");

}  // namespace gps::forge::script

#endif  // GPS_V3_FORGE_SCRIPT_TREE_H_
