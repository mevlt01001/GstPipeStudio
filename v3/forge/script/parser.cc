// parser.cc – a script's syntax tree, from its words. A line that cannot be
// read is one problem, and the parser goes on at the next line.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/script.h"
#include "forge/script/tree.h"

namespace gps::forge::script {
namespace {

class Parser {
 public:
  Parser(const std::vector<Token>& tokens, std::vector<ScriptProblem>& problems,
         const std::vector<Comment>& comments)
      : tokens_(tokens), problems_(problems), comments_(comments) {}

  Tree Run() {
    Tree tree;
    while (!At(TokenKind::kEnd)) {
      if (Take(TokenKind::kNewline)) continue;
      const bool kept = At(TokenKind::kName) && !Keyword(Peek().text) &&
                        Peek(1).kind == TokenKind::kOp && Peek(1).text == "=";
      if (kept || IsWord("on") || IsWord("def")) {
        std::vector<std::string> above;
        while (note_ < comments_.size() &&
               comments_[note_].line < Peek().line) {
          if (comments_[note_].alone) above.push_back(comments_[note_].text);
          ++note_;
        }
        Top top = kept ? Kept() : IsWord("on") ? Hook() : Function();
        top.notes = std::move(above);
        if (failed_) {
          failed_ = false;
          SkipBlock();
        } else {
          tree.tops.push_back(std::move(top));
        }
        continue;
      }
      const Token& t = Peek();
      Problem(problems_, t.line, t.column, "error",
              "only `on frame(f):`, a function `def name(x):` and a value "
              "that is kept, `count = 0`, stand at the left edge; the lines "
              "of a hook are indented under it");
      SkipBlock();
    }
    for (; note_ < comments_.size(); ++note_) {
      if (comments_[note_].alone) tree.tail.push_back(comments_[note_].text);
    }
    return tree;
  }

 private:
  const Token& Peek(size_t ahead = 0) const {
    return tokens_[std::min(at_ + ahead, tokens_.size() - 1)];
  }
  bool At(TokenKind kind) const { return Peek().kind == kind; }
  bool IsOp(const char* op) const {
    return At(TokenKind::kOp) && Peek().text == op;
  }
  bool IsWord(const char* word) const {
    return At(TokenKind::kName) && Peek().text == word;
  }
  bool Take(TokenKind kind) {
    if (!At(kind)) return false;
    ++at_;
    return true;
  }
  bool TakeOp(const char* op) {
    if (!IsOp(op)) return false;
    ++at_;
    return true;
  }
  const Token& Next() { return tokens_[std::min(at_++, tokens_.size() - 1)]; }

  // The line cannot be read: one problem, the first; the line is then given
  // up by the block reading it.
  void Fail(const std::string& message, const std::string& fix = "") {
    if (failed_) return;
    const Token& t = Peek();
    Problem(problems_, t.line, t.column, "error", message, fix);
    failed_ = true;
  }
  bool ExpectOp(const char* op, const std::string& message) {
    if (failed_) return false;
    if (TakeOp(op)) return true;
    Fail(message, op);
    return false;
  }
  bool ExpectNewline() {
    if (failed_) return false;
    if (Take(TokenKind::kNewline)) return true;
    Fail("the line should end here");
    return false;
  }
  std::string ExpectName(const std::string& message) {
    if (failed_) return "";
    if (!At(TokenKind::kName) || Keyword(Peek().text)) {
      Fail(message);
      return "";
    }
    return Next().text;
  }

  static bool Keyword(const std::string& w) {
    static const char* const kWords[]{
        "on",    "def",  "if",   "elif",  "else",     "for",    "in",
        "while", "pass", "drop", "break", "continue", "return", "and",
        "or",    "not",  "True", "False", "cpp",      "stop"};
    for (const char* k : kWords) {
      if (w == k) return true;
    }
    return false;
  }

  void SkipLine() {
    while (!At(TokenKind::kEnd) && !Take(TokenKind::kNewline)) ++at_;
    if (At(TokenKind::kRaw)) {
      ++at_;
      Take(TokenKind::kNewline);
    }
  }
  void SkipBlock() {
    SkipLine();
    if (!Take(TokenKind::kIndent)) return;
    int depth = 1;
    while (depth > 0 && !At(TokenKind::kEnd)) {
      if (At(TokenKind::kIndent)) ++depth;
      if (At(TokenKind::kDedent)) --depth;
      ++at_;
    }
  }

  // The comment after the words of this line, when there is one.
  std::string NoteOn(int line) {
    if (note_ < comments_.size() && comments_[note_].line == line &&
        !comments_[note_].alone) {
      return comments_[note_++].text;
    }
    return "";
  }

  // The comments alone on their lines above this line, as statements of the
  // block whose lines start at this column; those further left are another
  // block's.
  void Notes(int before, int column, std::vector<Stmt>& body) {
    while (note_ < comments_.size() && comments_[note_].line < before) {
      const Comment& c = comments_[note_];
      if (c.alone && c.column < column) return;
      if (c.alone) {
        Stmt s;
        s.kind = Stmt::Kind::kNote;
        s.op = c.text;
        s.line = c.line;
        s.column = c.column;
        body.push_back(std::move(s));
      }
      ++note_;  // a note after a line that could not be read goes with it
    }
  }

  Top TopHere(Top::Kind kind) {
    Top top;
    top.kind = kind;
    top.line = Peek().line;
    top.column = Peek().column;
    top.note = NoteOn(top.line);
    return top;
  }

  Top Kept() {
    Top kept = TopHere(Top::Kind::kKept);
    kept.name = Next().text;
    ++at_;  // =
    kept.value = Expression();
    ExpectNewline();
    return kept;
  }

  Top Function() {
    Top function = TopHere(Top::Kind::kFunction);
    ++at_;  // def
    function.name =
        ExpectName("a function's name comes after `def`: `def half(x):`");
    ExpectOp("(", "a function names what it is given in ( ): `def half(x):`");
    while (!failed_ && !IsOp(")")) {
      function.params.push_back(
          ExpectName("the name of what the function is given"));
      if (!TakeOp(",")) break;
    }
    ExpectOp(")", "the ( ) of a function's names is not closed");
    ExpectOp(":", "a function's line ends with a colon");
    if (!failed_) function.body = Block();
    return function;
  }

  Top Hook() {
    Top hook = TopHere(Top::Kind::kHook);
    ++at_;  // on
    hook.name = ExpectName("a hook's name comes after `on`: `on frame(f):`");
    ExpectOp("(", "a hook names what it is given in ( ): `on frame(f):`");
    if (!failed_ && !IsOp(")")) {
      hook.params.push_back(ExpectName("the name of what the hook is given"));
    }
    ExpectOp(")", "only one name goes in a hook's ( )");
    ExpectOp(":", "a hook's line ends with a colon");
    if (!failed_) hook.body = Block();
    return hook;
  }

  std::vector<Stmt> Block() {
    std::vector<Stmt> body;
    if (!ExpectNewline()) return body;
    if (!Take(TokenKind::kIndent)) {
      Fail("the lines of this block should be indented under it",
           "indent them, or write `pass`");
      return body;
    }
    const int column = Peek().column;
    while (!At(TokenKind::kDedent) && !At(TokenKind::kEnd)) {
      if (Take(TokenKind::kNewline)) continue;
      Notes(Peek().line, column, body);
      Stmt s = Statement();
      if (failed_) {
        failed_ = false;
        SkipBlock();
      } else {
        body.push_back(std::move(s));
      }
    }
    Notes(Peek().line, column, body);
    Take(TokenKind::kDedent);
    return body;
  }

  Stmt Statement() {
    Stmt s;
    s.line = Peek().line;
    s.column = Peek().column;
    s.note = NoteOn(s.line);
    if (At(TokenKind::kIndent)) {
      Fail("this line is indented more than the one above it");
      return s;
    }
    if (IsWord("if")) return If(std::move(s));
    if (IsWord("elif") || IsWord("else")) {
      Fail("an `" + Peek().text + "` belongs right after an `if` block");
      return s;
    }
    if (IsWord("for")) {
      ++at_;
      s.kind = Stmt::Kind::kFor;
      s.op = ExpectName("a for names its variable: `for p in f.pixels():`");
      if (failed_) return s;
      if (!IsWord("in")) {
        Fail("a for goes `for <name> in <what>:`", "in");
        return s;
      }
      ++at_;
      s.value = Expression();
      if (ExpectOp(":", "a for's line ends with a colon")) {
        s.blocks.push_back(Block());
      }
      return s;
    }
    if (IsWord("while")) {
      ++at_;
      s.kind = Stmt::Kind::kWhile;
      s.value = Expression();
      if (ExpectOp(":", "a while's line ends with a colon")) {
        s.blocks.push_back(Block());
      }
      return s;
    }
    if (IsWord("cpp")) {
      ++at_;
      s.kind = Stmt::Kind::kCpp;
      if (!ExpectOp(":", "a cpp block's line ends with a colon") ||
          !ExpectNewline()) {
        return s;
      }
      if (!At(TokenKind::kRaw)) {
        Fail("a cpp block holds C++ lines indented under it");
        return s;
      }
      std::string text = Next().text;
      size_t from = 0;
      while (from < text.size()) {
        const size_t end = text.find('\n', from);
        s.lines.push_back(text.substr(from, end - from));
        from = end + 1;
      }
      Take(TokenKind::kNewline);
      return s;
    }
    static const std::pair<const char*, Stmt::Kind> kSimple[]{
        {"pass", Stmt::Kind::kPass},         {"drop", Stmt::Kind::kDrop},
        {"stop", Stmt::Kind::kStop},         {"break", Stmt::Kind::kBreak},
        {"continue", Stmt::Kind::kContinue}, {"return", Stmt::Kind::kReturn}};
    for (const auto& [word, kind] : kSimple) {
      if (IsWord(word)) {
        ++at_;
        s.kind = kind;
        if (kind == Stmt::Kind::kReturn && !At(TokenKind::kNewline)) {
          s.value = Expression();
        }
        ExpectNewline();
        return s;
      }
    }
    if (IsWord("global")) {
      Fail(
          "`global` is not needed: a value kept at the left edge can be "
          "changed as it is");
      return s;
    }
    auto left = Expression();
    if (failed_) return s;
    static const char* const kAssign[]{"=", "+=", "-=", "*=", "/="};
    for (const char* op : kAssign) {
      if (TakeOp(op)) {
        if (left->kind != Expr::Kind::kName &&
            left->kind != Expr::Kind::kMember &&
            left->kind != Expr::Kind::kIndex) {
          Problem(problems_, left->line, left->column, "error",
                  "only a name, a member like `p.r` or a list's place, "
                  "`seen[0]`, can be given a value");
        }
        s.kind = Stmt::Kind::kAssign;
        s.op = op;
        s.target = std::move(left);
        s.value = Expression();
        ExpectNewline();
        return s;
      }
    }
    s.kind = Stmt::Kind::kExpr;
    s.value = std::move(left);
    ExpectNewline();
    return s;
  }

  Stmt If(Stmt s) {
    s.kind = Stmt::Kind::kIf;
    ++at_;  // if
    s.conditions.push_back(Expression());
    if (!ExpectOp(":", "an if's line ends with a colon")) return s;
    s.blocks.push_back(Block());
    while (!failed_ && IsWord("elif")) {
      ++at_;
      s.conditions.push_back(Expression());
      if (!ExpectOp(":", "an elif's line ends with a colon")) return s;
      s.blocks.push_back(Block());
    }
    if (!failed_ && IsWord("else")) {
      ++at_;
      if (!ExpectOp(":", "`else` is followed by a colon")) return s;
      s.blocks.push_back(Block());
    }
    return s;
  }

  std::unique_ptr<Expr> Make(Expr::Kind kind, std::string text, int line,
                             int column) {
    auto e = std::make_unique<Expr>();
    e->kind = kind;
    e->text = std::move(text);
    e->line = line;
    e->column = column;
    return e;
  }
  std::unique_ptr<Expr> Binary(std::string op, std::unique_ptr<Expr> a,
                               std::unique_ptr<Expr> b, const Token& at) {
    auto e = Make(Expr::Kind::kBinary, std::move(op), at.line, at.column);
    e->args.push_back(std::move(a));
    e->args.push_back(std::move(b));
    return e;
  }

  std::unique_ptr<Expr> Expression() { return Or(); }

  std::unique_ptr<Expr> Or() {
    auto e = And();
    while (IsWord("or")) {
      const Token at = Next();
      e = Binary("or", std::move(e), And(), at);
    }
    return e;
  }
  std::unique_ptr<Expr> And() {
    auto e = Not();
    while (IsWord("and")) {
      const Token at = Next();
      e = Binary("and", std::move(e), Not(), at);
    }
    return e;
  }
  std::unique_ptr<Expr> Not() {
    if (IsWord("not")) {
      const Token at = Next();
      auto e = Make(Expr::Kind::kUnary, "not", at.line, at.column);
      e->args.push_back(Not());
      return e;
    }
    return Compare();
  }
  std::unique_ptr<Expr> Compare() {
    auto e = Sum();
    static const char* const kOps[]{"==", "!=", "<=", ">=", "<", ">"};
    for (const char* op : kOps) {
      if (IsOp(op)) {
        const Token at = Next();
        e = Binary(op, std::move(e), Sum(), at);
        for (const char* again : kOps) {
          if (IsOp(again)) {
            Fail("compare two things at a time: `a < b and b < c`");
          }
        }
        return e;
      }
    }
    const bool without = IsWord("not") && Peek(1).kind == TokenKind::kName &&
                         Peek(1).text == "in";
    if (without || IsWord("in")) {
      const Token at = Next();
      if (without) ++at_;  // in
      e = Binary(without ? "not in" : "in", std::move(e), Sum(), at);
    }
    return e;
  }
  std::unique_ptr<Expr> Sum() {
    auto e = Term();
    while (IsOp("+") || IsOp("-")) {
      const Token at = Next();
      e = Binary(at.text, std::move(e), Term(), at);
    }
    return e;
  }
  std::unique_ptr<Expr> Term() {
    auto e = Unary();
    while (IsOp("*") || IsOp("/") || IsOp("//") || IsOp("%")) {
      const Token at = Next();
      e = Binary(at.text, std::move(e), Unary(), at);
    }
    return e;
  }
  std::unique_ptr<Expr> Unary() {
    if (IsOp("-")) {
      const Token at = Next();
      auto e = Make(Expr::Kind::kUnary, "-", at.line, at.column);
      e->args.push_back(Unary());
      return e;
    }
    return Postfix();
  }
  std::unique_ptr<Expr> Postfix() {
    auto e = Atom();
    while (true) {
      if (IsOp(".")) {
        const Token at = Next();
        auto m = Make(Expr::Kind::kMember,
                      ExpectName("a member's name comes after the dot"),
                      at.line, at.column + 1);
        m->args.push_back(std::move(e));
        e = std::move(m);
      } else if (IsOp("[")) {
        const Token at = Next();
        auto i = Make(Expr::Kind::kIndex, "", at.line, at.column);
        i->args.push_back(std::move(e));
        i->args.push_back(Expression());
        ExpectOp("]", "a list's place stands in [ ]: `seen[0]`");
        e = std::move(i);
      } else if (IsOp("(")) {
        const Token at = Next();
        auto c = Make(Expr::Kind::kCall, "", e->line, e->column);
        c->args.push_back(std::move(e));
        if (!IsOp(")")) {
          c->args.push_back(Expression());
          while (TakeOp(",")) c->args.push_back(Expression());
        }
        ExpectOp(")", "a call's ( ) is not closed");
        (void)at;
        e = std::move(c);
        if (failed_) return e;
      } else {
        return e;
      }
      if (failed_) return e;
    }
  }
  std::unique_ptr<Expr> Atom() {
    const Token& t = Peek();
    if (t.kind == TokenKind::kNumber) {
      ++at_;
      return Make(Expr::Kind::kNumber, t.text, t.line, t.column);
    }
    if (t.kind == TokenKind::kString) {
      ++at_;
      return Make(Expr::Kind::kString, t.text, t.line, t.column);
    }
    if (t.kind == TokenKind::kName && (t.text == "True" || t.text == "False")) {
      ++at_;
      return Make(Expr::Kind::kBool, t.text, t.line, t.column);
    }
    if (t.kind == TokenKind::kName && (t.text == "true" || t.text == "false")) {
      Fail("True and False are written with a capital letter",
           t.text == "true" ? "True" : "False");
      return Make(Expr::Kind::kNumber, "0", t.line, t.column);
    }
    if (t.kind == TokenKind::kName && !Keyword(t.text)) {
      ++at_;
      return Make(Expr::Kind::kName, t.text, t.line, t.column);
    }
    if (TakeOp("(")) {
      auto e = Expression();
      ExpectOp(")", "a ( is not closed on this line");
      return e;
    }
    if (IsOp("[")) {
      const Token at = Next();
      auto e = Make(Expr::Kind::kList, "", at.line, at.column);
      while (!failed_ && !IsOp("]")) {
        e->args.push_back(Expression());
        if (!TakeOp(",")) break;
      }
      ExpectOp("]", "a list is closed on its line: `[1, 2, 3]`");
      return e;
    }
    if (t.kind == TokenKind::kNewline) {
      Fail("the line ends where a value should come");
    } else {
      Fail("a value should come here, not `" + t.text + "`");
    }
    return Make(Expr::Kind::kNumber, "0", t.line, t.column);
  }

  const std::vector<Token>& tokens_;
  std::vector<ScriptProblem>& problems_;
  const std::vector<Comment>& comments_;
  size_t note_ = 0;  // the first comment not yet kept
  size_t at_ = 0;
  bool failed_ = false;
};

// What is read calls itself for what is inside, and so do all who go through
// the tree: a line or a nesting without end would use up the stack. The first
// token too many; none in what a person writes.
const Token* TooMuch(const std::vector<Token>& tokens) {
  constexpr int kInLine = 1000;
  constexpr int kNested = 50;
  int in_line = 0;
  int nested = 0;
  for (const Token& t : tokens) {
    in_line = t.kind == TokenKind::kNewline ? 0 : in_line + 1;
    if (t.kind == TokenKind::kIndent) ++nested;
    if (t.kind == TokenKind::kDedent) --nested;
    if (in_line > kInLine || nested > kNested) return &t;
  }
  return nullptr;
}

}  // namespace

Tree Parse(const std::vector<Token>& tokens,
           std::vector<ScriptProblem>& problems,
           const std::vector<Comment>& comments) {
  if (const Token* at = TooMuch(tokens)) {
    Problem(problems, at->line, at->column, "error",
            "this is too long or too deep to be read: give parts of it names, "
            "or put them in functions");
    return {};
  }
  return Parser(tokens, problems, comments).Run();
}

Tree ParseScript(std::string_view script,
                 std::vector<ScriptProblem>& problems) {
  std::vector<Comment> comments;
  const std::vector<Token> tokens = Lex(script, problems, &comments);
  return Parse(tokens, problems, comments);
}

}  // namespace gps::forge::script
