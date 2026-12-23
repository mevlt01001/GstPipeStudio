// translate.cc – a script's tree checked and written as C++: the types and
// names in each hook, the problems, and the C++ of each line.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "forge/codegen/codegen.h"
#include "forge/script/kinds.h"
#include "forge/script/script.h"
#include "forge/script/tree.h"
#include "forge/spec/spec.h"

namespace gps::forge::script {

namespace {

const char* Words(Type t) {
  switch (t) {
    case Type::kInt:
      return "a whole number";
    case Type::kFloat:
      return "a number";
    case Type::kBool:
      return "True or False";
    case Type::kText:
      return "a text";
    case Type::kFrame:
      return "a frame";
    case Type::kPixel:
      return "a pixel";
    case Type::kBuffer:
      return "a buffer";
    case Type::kRange:
      return "a range";
    case Type::kPixels:
      return "a frame's pixels";
    case Type::kAudio:
      return "an audio buffer";
    case Type::kSample:
      return "a sample";
    case Type::kSamples:
      return "a buffer's samples";
    case Type::kObject:
      return "an object";
    case Type::kObjects:
      return "what was found";
    case Type::kList:
      return "a list";
    case Type::kInts:
      return "a list of whole numbers";
    case Type::kFloats:
      return "a list of numbers";
    case Type::kBools:
      return "a list of True and False";
    case Type::kTexts:
      return "a list of texts";
    case Type::kError:
      break;
  }
  return "something";
}

bool Number(Type t) { return t == Type::kInt || t == Type::kFloat; }

// A list and what it holds; kError: neither.
constexpr std::pair<Type, Type> kListsOf[]{{Type::kInts, Type::kInt},
                                           {Type::kFloats, Type::kFloat},
                                           {Type::kBools, Type::kBool},
                                           {Type::kTexts, Type::kText}};
Type ListOf(Type held) {
  for (const auto& [list, value] : kListsOf) {
    if (value == held) return list;
  }
  return Type::kError;
}
Type HeldBy(Type list) {
  for (const auto& [l, value] : kListsOf) {
    if (l == list) return value;
  }
  return Type::kError;
}
bool IsList(Type t) { return t == Type::kList || HeldBy(t) != Type::kError; }

const char* CppType(Type t) {
  switch (t) {
    case Type::kList:
    case Type::kInts:
      return "std::vector<int64_t>";
    case Type::kFloats:
      return "std::vector<double>";
    case Type::kBools:
      return "std::vector<bool>";
    case Type::kTexts:
      return "std::vector<std::string>";
    case Type::kFloat:
      return "double";
    case Type::kBool:
      return "bool";
    case Type::kText:
      return "std::string";
    default:
      return "int64_t";
  }
}

const char* Zero(Type t) {
  switch (t) {
    case Type::kFloat:
      return " = 0.0";
    case Type::kBool:
      return " = false";
    case Type::kText:
    case Type::kList:
    case Type::kInts:
    case Type::kFloats:
    case Type::kBools:
    case Type::kTexts:
      return "";
    default:
      return " = 0";
  }
}

const char* const kFunctions[]{"clamp", "min",   "max",  "abs", "int",
                               "float", "round", "sqrt", "len", "sum",
                               "range", "print", "log"};
const char* const kListMethods[]{"append", "pop", "clear"};

// One a script may not name a thing of its own as. `sum` and `len` it may: the
// name it gives wins.
bool Taken(const std::string& name) {
  return IsFunction(name) && name != "sum" && name != "len";
}

bool CppReserved(const std::string& n) {
  static const std::set<std::string> kWords{
      "alignas",  "alignof",   "asm",       "auto",     "bitand",   "bitor",
      "bool",     "case",      "catch",     "char",     "class",    "compl",
      "const",    "constexpr", "decltype",  "default",  "delete",   "do",
      "double",   "enum",      "explicit",  "export",   "extern",   "final",
      "float",    "friend",    "goto",      "inline",   "int",      "long",
      "mutable",  "namespace", "new",       "noexcept", "nullptr",  "operator",
      "override", "private",   "protected", "public",   "register", "short",
      "signed",   "sizeof",    "static",    "struct",   "switch",   "template",
      "this",     "throw",     "try",       "typedef",  "typename", "union",
      "unsigned", "using",     "virtual",   "void",     "volatile", "xor",
      "std",      "src",       "frame",     "buffer",   "uint8_t",  "int64_t",
      "true",     "false",     "default"};
  return kWords.count(n) > 0 || n.rfind("gps_", 0) == 0 ||
         n.rfind("prop_", 0) == 0;
}

size_t Distance(const std::string& a, const std::string& b) {
  std::vector<size_t> row(b.size() + 1);
  for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
  for (size_t i = 1; i <= a.size(); ++i) {
    size_t diagonal = row[0];
    row[0] = i;
    for (size_t j = 1; j <= b.size(); ++j) {
      const size_t up = row[j];
      row[j] = std::min({row[j] + 1, row[j - 1] + 1,
                         diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
      diagonal = up;
    }
  }
  return row[b.size()];
}

std::string Closest(const std::string& name,
                    const std::vector<std::string>& known) {
  std::string best;
  size_t least = 3;
  for (const std::string& k : known) {
    const size_t d = Distance(name, k);
    if (d < least) {
      least = d;
      best = k;
    }
  }
  return best;
}

// Where an expression starts: its leftmost word.
const Expr& StartOf(const Expr& e) {
  if ((e.kind == Expr::Kind::kMember || e.kind == Expr::Kind::kCall ||
       e.kind == Expr::Kind::kIndex || e.kind == Expr::Kind::kBinary) &&
      !e.args.empty()) {
    return StartOf(*e.args[0]);
  }
  return e;
}

// Each line of C++ is tagged with its script line while it is written; the
// tags are taken out at the end, into CompiledScript::lines.
constexpr char kTagOpen = '\x01', kTagClose = '\x02';

std::string Tagged(const std::string& text, int line) {
  std::string out;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    if (text[at] != kTagOpen) {
      out += kTagOpen + std::to_string(line) + kTagClose;
    }
    out += text.substr(at, end - at) + "\n";
    at = end + 1;
  }
  return out;
}

struct Value {
  Type type = Type::kError;
  std::string cpp;
};

struct Local {
  Type type = Type::kError;
  int order = 0;
  bool conflict = false;
  bool read = false;
  bool in_cpp = false;  // C++ of the author's works with it
};

// The names one body works with: the hook's, or a function's.
struct Scope {
  std::map<std::string, Local> locals;
  std::map<std::string, std::pair<int, int>> first_at;
  std::set<std::string> assigned;
  std::string param;                 // the frame, audio or buffer
  std::string pixel_var;             // the pixel or the sample
  std::vector<std::string> objects;  // each a thing found, the innermost last
  Type walk = Type::kPixel;          // which of the two
  int next_order = 0, loops = 0, pixel_loop = 0, pixel_label = 0;
  bool loop_writes = false;  // the pixel loop changes its pixels
};

// A function of the script. What it is given is known from its calls.
struct Function {
  const Top* top = nullptr;
  Scope scope;
  std::vector<Type> params;     // of each one, kError: not known yet
  Type returns = Type::kError;  // what it gives back
  bool gives = false;           // it gives something back
  bool conflict = false;        // now one kind of value, now another
  bool called = false, in_cpp = false;
  std::set<std::string> calls;
  std::string cpp;
};

bool Item(Type t) {  // it is reached through its members, and not kept
  return t == Type::kFrame || t == Type::kPixel || t == Type::kBuffer ||
         t == Type::kPixels || t == Type::kRange || t == Type::kAudio ||
         t == Type::kSample || t == Type::kSamples || t == Type::kObject ||
         t == Type::kObjects;
}

class Translator {
 public:
  Translator(const Spec& spec, const Tree& tree,
             std::vector<ScriptProblem> problems)
      : tree_(tree),
        problems_(std::move(problems)),
        id_(spec.id),
        kind_(Resolved(spec)) {
    for (const Property& p : spec.properties) {
      std::string name = p.name;
      std::replace(name.begin(), name.end(), '-', '_');
      properties_[name] = &p;
    }
    for (const Port& p : spec.ports) {
      if (p.direction == Direction::kSink) formats_ = FormatsOf(p);
    }
  }

  CompiledScript Run() {
    const HookShape* shape = ShapeOf(kind_);
    if (shape == nullptr) {
      Say(1, 1, "error",
          "the language writes video and audio filters, transforms, sources "
          "and sinks; write a general element's work in C++");
      return Done("");
    }
    shape_ = shape;
    const Top* hook = nullptr;
    bool any = false;
    for (const Top& t : tree_.tops) {
      if (t.kind != Top::Kind::kHook) {
        Declare(t);
        continue;
      }
      any = true;
      if (t.name != shape->hook) {
        SayAt(t, "error",
              std::string("this element has one hook: `on ") + shape->hook +
                  "(…)`",
              shape->hook);
      } else if (hook != nullptr) {
        SayAt(t, "error",
              std::string("`on ") + shape->hook + "` is written twice");
      } else {
        hook = &t;
      }
    }
    std::string cpp;
    if (hook == nullptr) {
      if (!any && problems_.empty()) {
        Say(1, 1, "warning",
            std::string("nothing happens yet: write `on ") + shape->hook +
                shape->example + ":`");
      }
      cpp = Prelude() + std::string(kIndent) + shape->end + "\n";
    } else {
      cpp = Tagged(HookCpp(*hook), hook->line);
    }
    return Done(cpp);
  }

 private:
  static constexpr const char* kIndent = "        ";

  void Say(int line, int column, const char* severity, std::string message,
           std::string fix = "") {
    Problem(problems_, line, column, severity, std::move(message),
            std::move(fix));
  }
  template <class Node>
  void SayAt(const Node& n, const char* severity, std::string message,
             std::string fix = "") {
    Say(n.line, n.column, severity, std::move(message), std::move(fix));
  }

  CompiledScript Done(std::string cpp) {
    CompiledScript out;
    // Errors first, then warnings; each in the script's order.
    std::stable_sort(problems_.begin(), problems_.end(),
                     [](const ScriptProblem& a, const ScriptProblem& b) {
                       if (a.severity != b.severity) {
                         return a.severity == "error";
                       }
                       return a.line != b.line ? a.line < b.line
                                               : a.column < b.column;
                     });
    out.problems = std::move(problems_);
    if (out.Ok()) {
      size_t at = 0;
      while (at < cpp.size()) {
        size_t end = cpp.find('\n', at);
        if (end == std::string::npos) end = cpp.size();
        std::string line = cpp.substr(at, end - at);
        int from = 0;
        if (!line.empty() && line[0] == kTagOpen) {
          const size_t close = line.find(kTagClose);
          from = std::stoi(line.substr(1, close - 1));
          line.erase(0, close + 1);
        }
        out.cpp += line + "\n";
        out.lines.push_back(from);
        at = end + 1;
      }
      if (!kept_.empty() && cpp.find("gps_kept_") != std::string::npos) {
        includes_.insert("<any>");
        out.helpers = {
            "    std::any gps_kept_;  // what the script keeps between "
            "buffers"};
      }
      out.includes.assign(includes_.begin(), includes_.end());
    }
    return out;
  }

  // ---- the left edge: what is kept, and functions ----

  // A name for everywhere in the script: it stands for one thing.
  bool Free(const Top& t, const std::string& name) {
    if (CppReserved(name)) {
      SayAt(t, "error",
            "`" + name + "` is a name C++ or the studio keeps for itself");
    } else if (properties_.count(name)) {
      SayAt(t, "error",
            "`" + name + "` is a property already: give this another name");
    } else if (Taken(name)) {
      SayAt(t, "error",
            "`" + name +
                "` is a function of the language: give this another name");
    } else if (kept_.count(name) || functions_.count(name)) {
      SayAt(t, "error", "`" + name + "` stands at the left edge twice");
    } else {
      return true;
    }
    return false;
  }

  void Declare(const Top& t) {
    if (!Free(t, t.name)) return;
    if (t.kind == Top::Kind::kFunction) {
      Function& f = functions_[t.name];
      f.top = &t;
      f.params.assign(t.params.size(), Type::kError);
      return;
    }
    const auto written = [](const Expr& e) {
      const bool minus = e.kind == Expr::Kind::kUnary && e.text == "-";
      return (minus ? *e.args[0] : e).kind == Expr::Kind::kNumber ||
             e.kind == Expr::Kind::kBool || e.kind == Expr::Kind::kString;
    };
    const bool list = t.value->kind == Expr::Kind::kList;
    if (list ? !std::all_of(t.value->args.begin(), t.value->args.end(),
                            [&](const auto& a) { return written(*a); })
             : !written(*t.value)) {
      SayAt(StartOf(*t.value), "error",
            "what is kept begins as a number, a text, True or False, or a "
            "list of those: `" +
                t.name + " = 0`, `" + t.name + " = []`");
      return;
    }
    const Value first = Eval(*t.value);
    Local& local = kept_[t.name];
    local.type = first.type;
    local.order = static_cast<int>(kept_first_.size());
    kept_at_[t.name] = &t;
    kept_first_.emplace_back(t.name, first.cpp);
    if (list) includes_.insert("<vector>");
  }

  // Its fields, made when the first buffer comes, each by its name.
  std::string KeptCpp() {
    if (kept_first_.empty()) return "";
    const std::string i = kIndent;
    std::string fields, names;
    for (const auto& [name, first] : kept_first_) {
      const Local& local = kept_[name];
      const Top& at = *kept_at_[name];
      if (local.conflict) {
        SayAt(at, "error",
              "`" + name +
                  "` is given two kinds of value; one name holds one kind");
      } else if (!local.read) {
        SayAt(at, "warning", "`" + name + "` is kept but never used");
      }
      SayEmpty(local, name, at.line, at.column);
      const std::string value =
          IsList(local.type) ? ListCpp(*at.value, local.type) : first;
      fields += Tagged(
          i + "    " + CppType(local.type) + " " + name + " = " + value + ";\n",
          at.line);
      names += Tagged(
          i + "[[maybe_unused]] auto& " + name + " = gps_kept." + name + ";\n",
          at.line);
    }
    return i + "struct GpsKept {\n" + fields + i + "};\n" + i +
           "if (!gps_kept_.has_value()) gps_kept_.emplace<GpsKept>();\n" + i +
           "auto& gps_kept = *std::any_cast<GpsKept>(&gps_kept_);\n" + names;
  }

  void SayEmpty(const Local& local, const std::string& name, int line,
                int column) {
    if (local.type != Type::kList || local.in_cpp || !local.read) return;
    Say(line, column, "warning",
        "nothing is ever put in `" + name + "`: `" + name +
            ".append(…)` adds a value");
  }

  // A function's names, for this kind of each thing it is given.
  void Enter(Function& f) {
    for (size_t i = 0; i < f.params.size(); ++i) {
      const std::string& name = f.top->params[i];
      const Type t = f.params[i];
      if (t == Type::kPixel || t == Type::kSample) {
        in_.pixel_var = name;
        in_.walk = t;
      } else if (t == Type::kObject) {
        if (!IsObject(name)) in_.objects.push_back(name);
      } else if (t == shape_->param) {
        in_.param = name;
      } else {
        Local& local = in_.locals.try_emplace(name).first->second;
        local.order = -1;  // it stands in the ( )
        local.read = true;
        in_.first_at.try_emplace(name, f.top->line, f.top->column);
        in_.assigned.insert(name);
        if (t != Type::kError && local.type == Type::kError) local.type = t;
        if (Number(local.type) && t == Type::kFloat) local.type = t;
        if (IsList(t)) Widen(local.type, t, local.conflict);
      }
    }
  }

  // What the functions are given and give back, and every name's type: each
  // round carries what is known one call further.
  void Infer(const Top& hook) {
    report_ = false;
    CollectAll(hook);
    bool more = false;
    for (auto& [name, f] : functions_) {  // C++ calls it: it is given numbers
      for (Type& t : f.params) {
        if (!f.in_cpp || t != Type::kError) continue;
        t = Type::kFloat;
        more = true;
      }
    }
    if (more) CollectAll(hook);
    report_ = true;
  }

  void CollectAll(const Top& hook) {
    const size_t rounds = 4 + 3 * functions_.size();
    for (size_t round = 0; round < rounds; ++round) {
      Collect(hook.body);
      for (auto& entry : functions_) {
        Function& f = entry.second;
        if (f.called) Within(f, [&] { Collect(f.top->body); });
      }
    }
  }

  template <class Work>
  void Within(Function& f, Work work) {
    std::swap(in_, f.scope);
    function_ = &f;
    Enter(f);
    work();
    // What it puts in a list it is given is in the giver's list.
    for (size_t i = 0; i < f.params.size(); ++i) {
      if (!IsList(f.params[i])) continue;
      const Local& local = in_.locals[f.top->params[i]];
      Widen(f.params[i], local.type, f.conflict);
    }
    function_ = nullptr;
    std::swap(in_, f.scope);
  }

  // The functions the hook reaches, each after those it calls.
  void Order(const std::string& name, std::set<std::string>& open,
             std::vector<std::string>& order) {
    if (std::find(order.begin(), order.end(), name) != order.end()) return;
    const Function& f = functions_[name];
    if (!open.insert(name).second) {
      SayAt(*f.top, "error",
            "`" + name +
                "` calls itself, by itself or through another function: write "
                "a loop instead");
      return;
    }
    for (const std::string& called : f.calls) Order(called, open, order);
    order.push_back(name);
  }

  bool AlwaysReturns(const std::vector<Stmt>& body) const {
    const Stmt* last = nullptr;
    for (const Stmt& s : body) {
      if (s.kind != Stmt::Kind::kNote) last = &s;
    }
    if (last == nullptr) return false;
    if (last->kind == Stmt::Kind::kReturn || last->kind == Stmt::Kind::kCpp) {
      return true;
    }
    if (last->kind != Stmt::Kind::kIf ||
        last->blocks.size() == last->conditions.size()) {
      return false;
    }
    return std::all_of(last->blocks.begin(), last->blocks.end(),
                       [&](const auto& b) { return AlwaysReturns(b); });
  }

  std::string FunctionCpp(Function& f) {
    const Top& t = *f.top;
    std::set<std::string> seen;
    int items = 0, givens = 0;
    std::string params;
    for (size_t i = 0; i < t.params.size(); ++i) {
      const std::string& name = t.params[i];
      if (!seen.insert(name).second) {
        SayAt(t, "error", "`" + name + "` is written twice in the ( )");
      } else if (kept_.count(name) || functions_.count(name) ||
                 properties_.count(name) || Taken(name) ||
                 (CppReserved(name) && name != shape_->given)) {
        SayAt(t, "error",
              "`" + name + "` is taken: give what `" + t.name +
                  "` is given a name of its own");
      }
      const Type type = f.params[i];
      items += type == Type::kPixel || type == Type::kSample ? 1 : 0;
      givens += type == shape_->param ? 1 : 0;
      params += params.empty() ? "" : ", ";
      if (type == Type::kPixel) {
        params += "[[maybe_unused]] uint8_t* " + name +
                  ", [[maybe_unused]] int gps_x, [[maybe_unused]] int gps_y";
      } else if (type == Type::kSample) {
        params +=
            "[[maybe_unused]] int gps_at, [[maybe_unused]] int gps_i, "
            "[[maybe_unused]] int gps_c";
      } else if (type == Type::kObject) {
        params += "[[maybe_unused]] const gps::elem::FoundObject& " + name;
      } else if (type == shape_->param) {
        params +=
            "[[maybe_unused]] " + std::string(shape_->given_type) + " " + name;
      } else {
        const Type t = f.scope.locals[name].type;
        params += "[[maybe_unused]] " + std::string(CppType(t)) +
                  (IsList(t) ? "& " : " ") + name;
      }
    }
    if (items > 1 || givens > 1) {
      SayAt(t, "error",
            "`" + t.name +
                "` is given two of the same, such as two pixels: "
                "it takes one");
    }
    if (f.conflict) {
      SayAt(t, "error",
            "`" + t.name +
                "` gives back two kinds of value; it gives back one kind");
    } else if (f.gives && !AlwaysReturns(t.body)) {
      SayAt(t, "error",
            "`" + t.name +
                "` gives a value back only sometimes: end it with a `return` "
                "that gives one");
    }
    std::string text;
    Within(f, [&] {
      const std::string body = Block(t.body, 1);
      text = LocalsCpp(std::string(kIndent) + "    ") + body;
    });
    return Tagged(std::string(kIndent) + "auto " + t.name + " = [&](" + params +
                      ") -> " + (f.gives ? CppType(f.returns) : "void") +
                      " {\n" + text + kIndent + "};\n",
                  t.line);
  }

  // One nothing calls: what is wrong in it is said, and it is not written.
  void Uncalled(Function& f) {
    const auto flags =
        std::make_tuple(sat_, mod_, floordiv_, includes_, objects_used_,
                        near_used_, spot_used_, original_used_);
    Within(f, [&] { (void)Block(f.top->body, 1); });
    std::tie(sat_, mod_, floordiv_, includes_, objects_used_, near_used_,
             spot_used_, original_used_) = flags;
    SayAt(*f.top, "warning", "`" + f.top->name + "` is never called");
  }

  // The call as it is written: what the function is given, checked.
  Value OwnCall(const Expr& e, Function& f) {
    const std::string& name = e.args[0]->text;
    f.called = true;
    (function_ == nullptr ? hook_calls_ : function_->calls).insert(name);
    std::string list;
    if (e.args.size() - 1 != f.params.size()) {
      const size_t n = f.params.size();
      Bad(e, "`" + name + "` takes " +
                 (n == 0   ? "nothing in its ( )"
                  : n == 1 ? "one value"
                           : std::to_string(n) + " values"));
      return {};
    }
    bool bad = false;
    for (size_t i = 0; i < f.params.size(); ++i) {
      const Expr& arg = *e.args[i + 1];
      Value v;
      if (arg.kind == Expr::Kind::kName && !arg.text.empty() &&
          (arg.text == in_.pixel_var || arg.text == in_.param)) {
        v.type = arg.text == in_.param ? shape_->param : in_.walk;
        v.cpp = v.type == Type::kPixel    ? arg.text + ", gps_x, gps_y"
                : v.type == Type::kSample ? "gps_at, gps_i, gps_c"
                                          : shape_->given;
      } else if (arg.kind == Expr::Kind::kName && IsObject(arg.text)) {
        v = {Type::kObject, arg.text};
      } else {
        v = Eval(arg);
      }
      bad = bad || v.type == Type::kError;
      if (v.type == Type::kPixels || v.type == Type::kSamples ||
          v.type == Type::kObjects) {
        Bad(arg, std::string(Words(v.type)) + " cannot be given to a function");
        bad = true;
        continue;
      }
      if (IsList(v.type) && arg.kind != Expr::Kind::kName) {
        Bad(arg, "give the list a name first, and `" + name + "` that name");
        bad = true;
        continue;
      }
      Type& known = f.params[i];
      if (IsList(v.type) && (IsList(known) || known == Type::kError)) {
        // One list under two names: what one learns, the other knows.
        Local& local = *Find(arg.text);
        bool conflict = false;
        Widen(known, v.type, conflict);
        if (!conflict) Widen(local.type, known, local.conflict);
        v.type = conflict ? v.type : known;
      }
      if (v.type != Type::kError && known != v.type) {
        if (known == Type::kError) {
          known = v.type;
        } else if (Number(known) && Number(v.type)) {
          known = Type::kFloat;
        } else {
          Bad(arg, "`" + name + "` is given " + Words(known) + " here and " +
                       Words(v.type) + " there; it takes one kind");
          bad = true;
        }
      }
      list += (i == 0 ? "" : ", ") + v.cpp;
    }
    if (bad) return {};
    return {f.gives ? f.returns : Type::kError, name + "(" + list + ")"};
  }

  // ---- the hook ----

  std::string Prelude() const {
    std::string text;
    for (const char* at = shape_->prelude; *at != '\0';) {
      const char* end = std::strchr(at, '\n');
      text += std::string(kIndent) + std::string(at, end - at) + "\n";
      at = end + 1;
    }
    return text;
  }

  std::string LocalsCpp(const std::string& pad) {
    std::string text;
    std::vector<std::pair<int, std::string>> order;
    for (const auto& [name, local] : in_.locals) {
      const auto [line, column] = in_.first_at[name];
      if (local.conflict) {
        Say(line, column, "error",
            "`" + name +
                "` is given two kinds of value; one name holds one kind");
      }
      SayEmpty(local, name, line, column);
      if (local.order >= 0) order.emplace_back(local.order, name);
    }
    std::sort(order.begin(), order.end());
    for (const auto& [n, name] : order) {
      const Local& local = in_.locals[name];
      text += pad + "[[maybe_unused]] " + CppType(local.type) + " " + name +
              Zero(local.type) + ";\n";
      if (!local.read) {
        const auto [line, column] = in_.first_at[name];
        Say(line, column, "warning",
            "`" + name + "` is given a value but never used");
      }
    }
    return text;
  }

  std::string HookCpp(const Top& hook) {
    in_.param = hook.params.empty() ? "" : hook.params[0];
    if (!in_.param.empty() && in_.param != shape_->given &&
        CppReserved(in_.param)) {
      SayAt(hook, "error",
            "`" + in_.param + "` is a name C++ keeps for itself");
    }
    if (kept_.count(in_.param) || functions_.count(in_.param)) {
      SayAt(hook, "error", "`" + in_.param + "` stands at the left edge too");
    }
    // First pass: every name and its type.
    Infer(hook);
    // Second pass: the C++.
    std::string body = Block(hook.body, 0);
    std::vector<std::string> order;
    for (const std::string& name : hook_calls_) {
      std::set<std::string> open;
      Order(name, open, order);
    }
    std::string functions;
    for (const std::string& name : order) {
      functions += FunctionCpp(functions_[name]);
    }
    for (auto& [name, f] : functions_) {
      if (std::find(order.begin(), order.end(), name) == order.end()) {
        Uncalled(f);
      }
    }
    std::string top = Prelude();
    if (!in_.param.empty() && in_.param != shape_->given) {
      top += std::string(kIndent) + "[[maybe_unused]] " + shape_->given_type +
             " " + in_.param + " = " + shape_->given + ";\n";
    }
    for (const auto& [name, p] : properties_) {
      if (!used_properties_.count(name)) continue;
      top += std::string(kIndent) + "[[maybe_unused]] const " +
             CppType(TypeOfProperty(*p)) + " " + name + " = " +
             PropertyValue(*p) + ";\n";
    }
    top += KeptCpp();
    top += LocalsCpp(kIndent);
    if (sat_) {
      top += std::string(kIndent) +
             "auto gps_sat = [](double v) { return static_cast<uint8_t>(v < 0 "
             "? 0 : (v > 255 ? 255 : v)); };\n";
    }
    if (mod_) {
      top +=
          std::string(kIndent) +
          "auto gps_mod = [](int64_t a, int64_t b) { const int64_t r = a % b; "
          "return r != 0 && ((r < 0) != (b < 0)) ? r + b : r; };\n";
    }
    if (floordiv_) {
      top += std::string(kIndent) +
             "auto gps_floordiv = [](int64_t a, int64_t b) { const int64_t q = "
             "a / b; "
             "return a % b != 0 && ((a < 0) != (b < 0)) ? q - 1 : q; };\n";
    }
    if (objects_used_) {
      const std::string g = shape_->given;
      includes_.insert("<gps_elem/objects.h>");
      top += std::string(kIndent) +
             "const auto gps_found = gps::elem::foundObjects(" +
             (shape_->param == Type::kFrame
                  ? g + ".buffer(), " + g + ".width(), " + g + ".height()"
                  : g + ".get()") +
             ");\n";
    }
    if (pixels_used_) top += ChannelSetup() + PlaceSetup();
    if (samples_used_) top += SampleSetup();
    return top + functions + body + kIndent + shape_->end + "\n";
  }

  Type TypeOfProperty(const Property& p) const {
    switch (p.type) {
      case PropertyType::kBool:
        return Type::kBool;
      case PropertyType::kFloat:
      case PropertyType::kDouble:
        return Type::kFloat;
      case PropertyType::kString:
        return Type::kText;
      default:
        return Type::kInt;
    }
  }
  std::string PropertyValue(const Property& p) const {
    const std::string member = MemberOf(p);
    switch (p.type) {
      case PropertyType::kBool:
      case PropertyType::kString:
        return member;
      case PropertyType::kFloat:
      case PropertyType::kDouble:
        return "static_cast<double>(" + member + ")";
      default:
        return "static_cast<int64_t>(" + member + ")";
    }
  }

  // ---- samples ----

  // How a sample is read and written: S16LE and F32LE, interleaved.
  std::string SampleSetup() {
    bool other = formats_.empty();
    for (const std::string& f : formats_) {
      other = other || (f != "S16LE" && f != "F32LE");
    }
    if (formats_.empty()) {
      Say(samples_line_, samples_column_, "warning",
          "the input takes any format, and samples() reads S16LE and F32LE: "
          "name the formats in the input's caps");
    } else if (other) {
      Say(samples_line_, samples_column_, "warning",
          "samples() reads S16LE and F32LE only: buffers in other formats go "
          "on unchanged");
    }
    includes_.insert("<cmath>");
    const std::string g = shape_->given, i = kIndent;
    return i +
           "const bool gps_f32 = m_inInfo->format() == "
           "GST_AUDIO_FORMAT_F32LE && " +
           g + ".isInterleaved();\n" + i +
           "const bool gps_s16 = m_inInfo->format() == "
           "GST_AUDIO_FORMAT_S16LE && " +
           g + ".isInterleaved();\n" + i +
           "auto gps_get = [&](int at) { return gps_f32 ? double{" + g +
           ".samplesAs<float>()[at]} : " + g +
           ".samplesAs<int16_t>()[at] / 32768.0; };\n" + i +
           "auto gps_put = [&](int at, double v) {\n" + i +
           "    v = v < -1.0 ? -1.0 : (v > 1.0 ? 1.0 : v);\n" + i +
           "    if (gps_f32) {\n" + i + "        " + g +
           ".samplesAs<float>()[at] = static_cast<float>(v);\n" + i +
           "    } else {\n" + i + "        " + g +
           ".samplesAs<int16_t>()[at] = "
           "static_cast<int16_t>(std::lround(v * 32767.0));\n" +
           i + "    }\n" + i + "};\n" +
           (other
                ? i + "if (!gps_f32 && !gps_s16)" +
                      Unread("gst_audio_format_to_string(m_inInfo->format())") +
                      "\n"
                : "");
  }

  // ---- pixels ----

  // The channels the frame's formats have, set once for the frame.
  std::string ChannelSetup() {
    std::vector<const Layout*> layouts;
    for (const std::string& f : formats_) {
      const Layout* found = nullptr;
      for (const Layout& l : kLayouts) {
        if (f == l.name) found = &l;
      }
      if (found != nullptr) {
        layouts.push_back(found);
      } else {
        Say(pixels_line_, pixels_column_, "warning",
            "pixels() does not read " + f + ": frames in it go on unchanged");
      }
    }
    if (formats_.empty()) {
      Say(pixels_line_, pixels_column_, "warning",
          "the input takes any format, and pixels() reads only RGB-like "
          "formats and GRAY8: name the formats in the input's caps");
      for (const Layout& l : kLayouts) layouts.push_back(&l);
    }
    std::string text = kIndent;
    bool first = true;
    for (const char* c : kChannels) {
      if (!channels_.count(c)) continue;
      text += std::string(first ? "int " : ", ") + "gps_" + c + " = -1";
      first = false;
    }
    text = first ? "" : text + ";\n";
    if (Guarded()) {
      text +=
          std::string(kIndent) + "[[maybe_unused]] bool gps_known = true;\n";
    }
    text +=
        std::string(kIndent) + "switch (" + shape_->given + ".format()) {\n";
    for (const Layout* l : layouts) {
      text +=
          std::string(kIndent) + "    case GST_VIDEO_FORMAT_" + l->name + ":";
      for (const char* c : kChannels) {
        if (channels_.count(c) && ChannelIn(*l, c) >= 0) {
          text += std::string(" gps_") + c + " = " +
                  std::to_string(ChannelIn(*l, c)) + ";";
        }
      }
      text += " break;\n";
    }
    const bool all = !formats_.empty() && layouts.size() == formats_.size();
    text += std::string(kIndent) +
            "    default:" + (Guarded() ? " gps_known = false;" : "") +
            (all ? ""
                 : Unread("gst_video_format_to_string(" +
                          std::string(shape_->given) + ".format())")) +
            " break;\n" + kIndent + "}\n";
    for (const char* c : kChannels) {
      if (!channels_.count(c)) continue;
      size_t having = 0;
      std::string without;
      for (const Layout* l : layouts) {
        if (ChannelIn(*l, c) >= 0) {
          ++having;
        } else if (!formats_.empty()) {
          without += (without.empty() ? "" : ", ") + std::string(l->name);
        }
      }
      const auto [line, column] = channels_[c];
      if (having == 0) {
        Say(line, column, "error",
            std::string("none of the input's formats has `") + c + "`");
      } else if (!without.empty()) {
        Say(line, column, "warning",
            without + " has no `" + c +
                "`: there it reads 0, and giving it a "
                "value does nothing");
      }
    }
    return text;
  }

  // One pixel by its place. Read outside the frame it is the nearest one in
  // it; written there, nothing happens.
  std::string PlaceSetup() {
    const std::string g = shape_->given, i = kIndent;
    const std::string nearest =
        i +
        "    const auto gps_px = static_cast<int>(std::clamp<int64_t>(x, "
        "0, " +
        g + ".width() - 1));\n" + i +
        "    const auto gps_py = static_cast<int>(std::clamp<int64_t>(y, 0, " +
        g + ".height() - 1));\n";
    std::string text;
    if (near_used_) {
      text += i +
              "auto gps_near = [&](int64_t x, int64_t y) -> const "
              "uint8_t* {\n" +
              nearest + i + "    return " + g + ".row(0, gps_py) + gps_px * " +
              g + ".pixelStride(0);\n" + i + "};\n";
    }
    if (spot_used_) {
      text += i + "auto gps_spot = [&](int64_t x, int64_t y) -> uint8_t* {\n" +
              i + "    if (x < 0 || y < 0 || x >= " + g +
              ".width() || y >= " + g + ".height()) return nullptr;\n" + i +
              "    return " + g + ".row(0, static_cast<int>(y)) + x * " + g +
              ".pixelStride(0);\n" + i + "};\n";
    }
    if (original_used_) {
      includes_.insert("<vector>");
      text +=
          i + "// The frame as it came, before anything here changes it.\n" +
          i + "const std::vector<uint8_t> gps_came(" + g + ".row(0, 0), " + g +
          ".row(0, " + g + ".height() - 1) + " + g + ".width() * " + g +
          ".pixelStride(0));\n" + i +
          "auto gps_original = [&](int64_t x, int64_t y) -> const "
          "uint8_t* {\n" +
          nearest + i + "    return gps_came.data() + gps_py * " + g +
          ".planeStride(0) + gps_px * " + g + ".pixelStride(0);\n" + i + "};\n";
    }
    if (near_used_ || original_used_) includes_.insert("<algorithm>");
    return text;
  }

  // The C++ that reads a channel, and whether it may be missing.
  bool ChannelAlways(const std::string& c) const {
    if (formats_.empty()) return false;
    for (const std::string& f : formats_) {
      bool has = false;
      for (const Layout& l : kLayouts) {
        if (f == l.name && ChannelIn(l, c) >= 0) has = true;
      }
      if (!has) return false;
    }
    return true;
  }

  // ---- first pass ----

  void Collect(const std::vector<Stmt>& body) {
    for (const Stmt& s : body) {
      for (const auto& c : s.conditions) (void)Eval(*c);
      if (s.kind == Stmt::Kind::kCpp) {
        for (const std::string& line : s.lines) MarkWordsIn(line);
      }
      if (s.kind == Stmt::Kind::kExpr) (void)Statement(s, 0);
      if (s.kind == Stmt::Kind::kWhile) (void)Eval(*s.value);
      if (s.kind == Stmt::Kind::kReturn && s.value != nullptr &&
          function_ != nullptr) {
        const Type t = Eval(*s.value).type;
        function_->gives = true;
        if (t != Type::kError && !Item(t) && !IsList(t)) {
          Widen(function_->returns, t, function_->conflict);
        }
      }
      if (s.kind == Stmt::Kind::kAssign) CollectAssign(s);
      if (s.kind == Stmt::Kind::kFor) {
        const bool walk = IsWalk(*s.value);
        if (!walk) {
          const bool range = s.value->kind == Expr::Kind::kCall;
          Merge(s.op, range ? Type::kInt : HeldBy(Eval(*s.value).type), s.line,
                s.column + 4);
          if (range) {
            for (size_t i = 1; i < s.value->args.size(); ++i) {
              (void)Eval(*s.value->args[i]);
            }
          }
        }
        if (walk && WalkOf(*s.value) == Type::kObject) {
          in_.objects.push_back(s.op);
          Collect(s.blocks[0]);
          in_.objects.pop_back();
          continue;
        }
        const std::string outer = in_.pixel_var;
        const Type outer_walk = in_.walk;
        if (walk) {
          in_.pixel_var = s.op;
          in_.walk = WalkOf(*s.value);
        }
        Collect(s.blocks[0]);
        in_.pixel_var = outer;
        in_.walk = outer_walk;
        continue;
      }
      for (const auto& block : s.blocks) Collect(block);
    }
  }

  void CollectAssign(const Stmt& s) {
    Type t = Eval(*s.value).type;
    if (s.target->kind == Expr::Kind::kIndex) {
      (void)Eval(*s.target->args[1]);
      Hold(*s.target->args[0], t);
    }
    if (s.target->kind == Expr::Kind::kMember && IsPlace(*s.target->args[0])) {
      (void)Eval(*s.target);
    }
    if (s.target->kind != Expr::Kind::kName) return;
    const std::string& name = s.target->text;
    if (properties_.count(name) || name == in_.param || Taken(name) ||
        functions_.count(name) || name == in_.pixel_var || IsObject(name)) {
      return;
    }
    if (s.op != "=") {
      const Local* local = Find(name);
      t = Arithmetic(s.op.substr(0, 1),
                     local == nullptr ? Type::kError : local->type, t);
    }
    Merge(name, t, s.target->line, s.target->column);
  }

  // A name of this body, or a kept one.
  Local* Find(const std::string& name) {
    if (auto it = in_.locals.find(name); it != in_.locals.end()) {
      return &it->second;
    }
    auto it = kept_.find(name);
    return it == kept_.end() ? nullptr : &it->second;
  }

  static void Widen(Type& now, Type t, bool& conflict) {
    if (now == Type::kError || now == t) {
      now = t;
    } else if (Number(now) && Number(t)) {
      now = Type::kFloat;
    } else if (IsList(now) && t == Type::kList) {
      return;  // nothing new
    } else if (now == Type::kList && IsList(t)) {
      now = t;
    } else if (Number(HeldBy(now)) && Number(HeldBy(t))) {
      now = Type::kFloats;
    } else {
      conflict = true;
    }
  }

  // The list this name is, or nullptr.
  Local* ListNamed(const Expr& e) {
    Local* local = e.kind == Expr::Kind::kName ? Find(e.text) : nullptr;
    return local != nullptr && IsList(local->type) ? local : nullptr;
  }
  // The list of this name holds such a value.
  void Hold(const Expr& list, Type value) {
    if (Local* local = ListNamed(list)) {
      Widen(local->type, ListOf(value), local->conflict);
    }
  }

  void Merge(const std::string& name, Type t, int line, int column) {
    Local* local = Find(name);
    if (local == nullptr) {
      local = &in_.locals[name];
      local->order = in_.next_order++;
      in_.first_at[name] = {line, column};
    }
    if (t != Type::kError && !Item(t)) Widen(local->type, t, local->conflict);
  }

  static Type Arithmetic(const std::string& op, Type a, Type b) {
    if (IsList(a) || IsList(b)) return Type::kError;
    if (a == Type::kError || b == Type::kError) return Type::kError;
    if (op == "/") return Number(a) && Number(b) ? Type::kFloat : Type::kError;
    if (op == "+" && a == Type::kText && b == Type::kText) return Type::kText;
    if (Number(a) && Number(b)) {
      return a == Type::kFloat || b == Type::kFloat ? Type::kFloat : Type::kInt;
    }
    return Type::kError;
  }

  bool IsObject(const std::string& name) const {
    return std::find(in_.objects.begin(), in_.objects.end(), name) !=
           in_.objects.end();
  }

  // pixels(), samples(), objects(): what a for walks one item at a time.
  bool IsWalk(const Expr& e) const {
    return e.kind == Expr::Kind::kCall && e.args.size() == 1 &&
           e.args[0]->kind == Expr::Kind::kMember &&
           (e.args[0]->text == "pixels" || e.args[0]->text == "samples" ||
            e.args[0]->text == "objects");
  }
  static Type WalkOf(const Expr& e) {
    const std::string& walked = e.args[0]->text;
    return walked == "samples"   ? Type::kSample
           : walked == "objects" ? Type::kObject
                                 : Type::kPixel;
  }

  // ---- values ----

  void Bad(const Expr& e, std::string message, std::string fix = "") {
    if (report_) SayAt(e, "error", std::move(message), std::move(fix));
  }

  std::vector<std::string> KnownNames() const {
    std::vector<std::string> names;
    for (const auto& [n, l] : in_.locals) names.push_back(n);
    for (const auto& [n, l] : kept_) names.push_back(n);
    for (const auto& [n, f] : functions_) names.push_back(n);
    for (const auto& [n, p] : properties_) names.push_back(n);
    for (const char* f : kFunctions) names.emplace_back(f);
    if (!in_.param.empty()) names.push_back(in_.param);
    if (!in_.pixel_var.empty()) names.push_back(in_.pixel_var);
    names.insert(names.end(), in_.objects.begin(), in_.objects.end());
    return names;
  }

  Value Eval(const Expr& e) {
    switch (e.kind) {
      case Expr::Kind::kNumber:
        return NumberValue(e);
      case Expr::Kind::kString:
        return {Type::kText, "std::string(" + CppLiteral(e.text) + ")"};
      case Expr::Kind::kBool:
        return {Type::kBool, e.text == "True" ? "true" : "false"};
      case Expr::Kind::kName:
        return NameValue(e);
      case Expr::Kind::kMember:
        return MemberValue(e);
      case Expr::Kind::kCall:
        return CallValue(e);
      case Expr::Kind::kIndex:
        return IndexValue(e);
      case Expr::Kind::kList:
        return ListValue(e);
      case Expr::Kind::kUnary:
        return UnaryValue(e);
      case Expr::Kind::kBinary:
        return BinaryValue(e);
    }
    return {};
  }

  // ---- lists ----

  static constexpr const char* kLists = "<gps_elem/lists.h>";

  // [a, b]: of what is widest in it.
  Value ListValue(const Expr& e) {
    Type type = Type::kList;
    bool conflict = false;
    for (const auto& a : e.args) {
      const Value v = Eval(*a);
      if (v.type == Type::kError) return {};
      if (ListOf(v.type) == Type::kError) {
        Bad(*a, "a list holds numbers, texts, True and False, not " +
                    std::string(Words(v.type)));
        return {};
      }
      Widen(type, ListOf(v.type), conflict);
    }
    if (conflict) {
      Bad(e,
          "a list holds one kind of value: numbers, or texts, or True and "
          "False");
      return {};
    }
    includes_.insert("<vector>");
    return {type, ListCpp(e, type)};
  }

  // Its C++, as a list of this type.
  std::string ListCpp(const Expr& e, Type type) {
    std::string text;
    for (const auto& a : e.args) {
      const Value v = Eval(*a);
      text += (text.empty() ? "" : ", ") +
              (type == Type::kFloats && v.type == Type::kInt
                   ? "static_cast<double>(" + v.cpp + ")"
                   : v.cpp);
    }
    return std::string(CppType(type)) + "{" + text + "}";
  }

  // A list's place, a whole number; "" when it is not one.
  std::string PlaceIn(const Expr& e) {
    const Value v = Eval(e);
    if (v.type == Type::kError) return "";
    if (v.type != Type::kInt) {
      Bad(StartOf(e),
          "a place in a list is a whole number: 0 is the first; "
          "`int(…)` makes one");
      return "";
    }
    return v.cpp;
  }

  Value IndexValue(const Expr& e) {
    const Value list = Eval(*e.args[0]);
    const std::string at = PlaceIn(*e.args[1]);
    if (list.type == Type::kError) return {};
    if (!IsList(list.type)) {
      Bad(StartOf(e),
          "only a list has places, not " + std::string(Words(list.type)));
      return {};
    }
    if (at.empty()) return {};
    includes_.insert(kLists);
    return {Held(list.type), "gps::elem::listAt(" + list.cpp + ", " + at + ")"};
  }
  // One nothing was put in reads as whole numbers, once all is known.
  Type Held(Type list) const {
    return list == Type::kList && report_ ? Type::kInt : HeldBy(list);
  }

  // `seen.append(1)`; nullopt when what is called is not a list's.
  std::optional<Value> ListCall(const Expr& e) {
    const Expr& callee = *e.args[0];
    if (callee.kind != Expr::Kind::kMember) return std::nullopt;
    const Expr& name = *callee.args[0];
    Local* list = ListNamed(name);
    if (list == nullptr) return std::nullopt;
    const std::string& m = callee.text;
    const size_t given = e.args.size() - 1;
    includes_.insert(kLists);
    if (!IsListMethod(m)) {
      Bad(callee, ListHas(), Closest(m, {"append", "pop", "clear"}));
      return Value{};
    }
    if (report_ && in_.locals.count(name.text) &&
        !in_.assigned.count(name.text)) {
      (void)NameValue(name);  // says that it has no value yet
    }
    if (m == "append") {
      if (given != 1) {
        Bad(e, "`append` takes the one value to add");
        return Value{};
      }
      const Value v = Eval(*e.args[1]);
      if (v.type == Type::kError) return Value{};
      if (ListOf(v.type) == Type::kError) {
        Bad(*e.args[1], "a list holds numbers, texts, True and False, not " +
                            std::string(Words(v.type)));
        return Value{};
      }
      Hold(name, v.type);
      return Value{Type::kError,
                   "gps::elem::listAdd(" + name.text + ", " + v.cpp + ")"};
    }
    if (m == "clear") {
      if (given != 0) {
        Bad(e, "`clear` takes nothing in its ( )");
        return Value{};
      }
      return Value{Type::kError, name.text + ".clear()"};
    }
    if (given > 1) {
      Bad(e, "`pop` takes a place, 0 for the first, or nothing for the last");
      return Value{};
    }
    const std::string at = given == 0 ? "-1" : PlaceIn(*e.args[1]);
    if (at.empty()) return Value{};
    return Value{Held(list->type),
                 "gps::elem::listTake(" + name.text + ", " + at + ")"};
  }
  static std::string ListHas() {
    return "a list has append(…), pop() and clear(); `len(…)` says how many "
           "it holds, `[0]` is its first";
  }

  Value NumberValue(const Expr& e) {
    const std::string& t = e.text;
    if (t.find_first_of(".eE") != std::string::npos) {
      return {Type::kFloat, t[0] == '.' ? "0" + t : t};
    }
    uint64_t n = 0;
    for (char c : t) {
      const auto most =
          static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
      if (n > (most - static_cast<uint64_t>(c - '0')) / 10) {
        Bad(e, "this number is too big for a whole number");
        return {Type::kInt, "0"};
      }
      n = n * 10 + static_cast<uint64_t>(c - '0');
    }
    return {Type::kInt, n > 2147483647ULL ? t + "LL" : t};
  }

  // While a function is read, its scope and the hook's have changed places.
  bool OfHook(const std::string& name) const {
    const Scope& hook = function_->scope;
    return !name.empty() && (name == hook.param || hook.locals.count(name) > 0);
  }

  Value NameValue(const Expr& e) {
    const std::string& n = e.text;
    if (n == in_.pixel_var && !n.empty()) {
      Bad(e, "a pixel is used through its members: `" + n + ".r`, `" + n +
                 ".x` …");
      return {};
    }
    if (IsObject(n)) {
      Bad(e, "an object is used through its members: `" + n + ".label`, `" + n +
                 ".left` …");
      return {};
    }
    if (n == in_.param && !n.empty()) {
      Bad(e, "`" + n + "` is used through its members, such as `" + n +
                 (shape_->param == Type::kFrame ? ".width`" : ".size`"));
      return {};
    }
    if (Local* local = Find(n)) {
      if (report_) {
        local->read = true;
        if (in_.locals.count(n) && !in_.assigned.count(n)) {
          SayAt(e, "warning",
                "`" + n + "` may be used before it is given a value");
          in_.assigned.insert(n);
        }
      }
      return {local->type, n};
    }
    if (auto it = properties_.find(n); it != properties_.end()) {
      if (report_) used_properties_.insert(n);
      return {TypeOfProperty(*it->second), n};
    }
    if (IsFunction(n) || functions_.count(n)) {
      Bad(e, "`" + n + "` is a function: call it, as `" + n + "(…)`");
      return {};
    }
    if (function_ != nullptr && OfHook(n)) {
      const std::string& f = function_->top->name;
      Bad(e, "`" + n + "` belongs to the hook: `" + f +
                 "` knows what it is given in its ( ) and what is kept at the "
                 "left edge");
      return {};
    }
    Bad(e, "there is no name `" + n + "`", Closest(n, KnownNames()));
    return {};
  }

  Value MemberValue(const Expr& e) {
    const Expr& object = *e.args[0];
    const std::string& m = e.text;
    Type type = Type::kError;
    if (object.kind == Expr::Kind::kName && object.text == in_.pixel_var &&
        !in_.pixel_var.empty()) {
      type = in_.walk;
    } else if (object.kind == Expr::Kind::kName && object.text == in_.param &&
               !in_.param.empty()) {
      type = shape_->param;
    } else if (object.kind == Expr::Kind::kName && IsObject(object.text)) {
      return ObjectMember(e, object.text);
    } else if (OfFrame(object)) {
      return PlaceMember(e);
    } else {
      const Value v = Eval(object);
      if (IsList(v.type)) {
        Bad(e, ListHas(), Closest(m, {"append", "pop", "clear"}));
      } else if (v.type != Type::kError) {
        Bad(e, std::string(Words(v.type)) + " has no members");
      }
      return {};
    }
    const std::string& g = shape_->given;
    if (FindsObjects(*shape_) && type == shape_->param) {
      if (m == "found") {
        if (report_) objects_used_ = true;
        return {Type::kInt, "static_cast<int64_t>(gps_found.size())"};
      }
      if (m == "objects") {
        Bad(e, "objects() is walked by a for: `for o in " + object.text +
                   ".objects():`");
        return {};
      }
    }
    if (type == Type::kFrame) {
      if (m == "width" || m == "height") {
        return {Type::kInt, "static_cast<int64_t>(" + g + "." + m + "())"};
      }
      if (m == "format") {
        return {Type::kText,
                "std::string(gst_video_format_to_string(" + g + ".format()))"};
      }
      if (m == "pixels") {
        Bad(e, "pixels() is walked by a for: `for p in " + object.text +
                   ".pixels():`");
        return {};
      }
      if (m == "pixel" || m == "original") {
        SayOnePixel(e, object.text);
        return {};
      }
      Bad(e,
          "a frame has width, height, format, pixels(), one pixel by its "
          "place, "
          "pixel(x, y) and original(x, y), and what a detector found in it: "
          "objects() and found (how many)",
          Closest(m, {"width", "height", "format", "pixels", "pixel",
                      "original", "objects", "found"}));
      return {};
    }
    if (type == Type::kAudio) {
      if (m == "channels" || m == "rate") {
        return {Type::kInt, "static_cast<int64_t>(" + g + "." + m + "())"};
      }
      if (m == "count") {
        return {Type::kInt, "static_cast<int64_t>(" + g + ".samples())"};
      }
      if (m == "samples") {
        Bad(e, "samples() is walked by a for: `for s in " + object.text +
                   ".samples():`");
        return {};
      }
      Bad(e,
          "an audio buffer has channels, rate, count (samples in each "
          "channel) and samples()",
          Closest(m, {"channels", "rate", "count", "samples"}));
      return {};
    }
    if (type == Type::kSample) {
      if (m == "value") return {Type::kFloat, "gps_get(gps_at)"};
      if (m == "channel") return {Type::kInt, "int64_t{gps_c}"};
      if (m == "index") return {Type::kInt, "int64_t{gps_i}"};
      Bad(e,
          "a sample has value (from -1 to 1), channel and index (its place in "
          "the channel)",
          Closest(m, {"value", "channel", "index"}));
      return {};
    }
    if (type == Type::kPixel) {
      if (m == "x" || m == "y") {
        return {Type::kInt, std::string("int64_t{gps_") + m + "}"};
      }
      if (IsChannel(m)) {
        if (report_) {
          channels_.try_emplace(
              m, std::make_pair(StartOf(e).line, StartOf(e).column));
        }
        const std::string at = object.text + "[gps_" + m + "]";
        if (ChannelAlways(m)) return {Type::kInt, "int64_t{" + at + "}"};
        return {Type::kInt,
                "(gps_" + m + " >= 0 ? int64_t{" + at + "} : int64_t{0})"};
      }
      Bad(e, "a pixel has x, y and its channels r, g, b, a, gray",
          Closest(m, {"x", "y", "r", "g", "b", "a", "gray"}));
      return {};
    }
    // a buffer
    if (m == "size") {
      return {Type::kInt, "static_cast<int64_t>(" + g + ".size())"};
    }
    if (m == "pts" || m == "duration") {
      return {Type::kInt, "(GST_CLOCK_TIME_IS_VALID(" + g + "." + m +
                              "()) ? static_cast<int64_t>(" + g + "." + m +
                              "()) : int64_t{-1})"};
    }
    if (m == "index" && *shape_->index != '\0') {
      return {Type::kInt, shape_->index};
    }
    if (*shape_->index != '\0') {
      Bad(e,
          "a buffer has size, pts, duration and index (how many came before "
          "it)",
          Closest(m, {"size", "pts", "duration", "index"}));
    } else {
      Bad(e,
          "a buffer has size, pts, duration, and what a detector found in it: "
          "objects() and found (how many)",
          Closest(m, {"size", "pts", "duration", "objects", "found"}));
    }
    return {};
  }

  void SayOnePixel(const Expr& e, const std::string& frame) {
    Bad(e, "one pixel is used through its colours: `" + frame + "." + e.text +
               "(0, 0).r`");
  }

  // `f.pixel(x, y)` of the frame this body is given.
  bool OfFrame(const Expr& e) const {
    return IsPlace(e) && shape_->param == Type::kFrame && !in_.param.empty() &&
           e.args[0]->args[0]->text == in_.param;
  }

  // Its x and y as the C++ of two whole numbers; "" when they are not two.
  std::string PlaceOf(const Expr& call) {
    if (call.args.size() != 3) {
      Bad(call, "`" + call.args[0]->text +
                    "` takes two numbers: how far from the left, how far from "
                    "the top");
      return "";
    }
    std::string text;
    for (size_t i = 1; i < 3; ++i) {
      const Value v = Eval(*call.args[i]);
      if (v.type == Type::kError) return "";
      if (!Number(v.type)) {
        Bad(*call.args[i], "a pixel's place is two numbers, not " +
                               std::string(Words(v.type)));
        return "";
      }
      if (v.type == Type::kFloat) includes_.insert("<cmath>");
      text += (i == 1 ? "" : ", ") +
              (v.type == Type::kInt
                   ? v.cpp
                   : "static_cast<int64_t>(std::floor(" + v.cpp + "))");
    }
    return text;
  }

  // A colour of one pixel is used: the frame's channels are needed.
  void UseChannel(const Expr& member) {
    const Expr& at = StartOf(member);
    channels_.try_emplace(member.text, std::make_pair(at.line, at.column));
    pixels_used_ = true;
    if (pixels_line_ == 0) {
      pixels_line_ = at.line;
      pixels_column_ = at.column;
    }
  }

  // `f.pixel(x, y).r`
  Value PlaceMember(const Expr& e) {
    const Expr& call = *e.args[0];
    const Expr& callee = *call.args[0];
    const std::string at = PlaceOf(call);
    if (!IsChannel(e.text)) {
      Bad(e, "one pixel has its colours: r, g, b, a, gray",
          Closest(e.text, {"r", "g", "b", "a", "gray"}));
      return {};
    }
    if (at.empty()) return {};
    const bool original = callee.text == "original";
    if (report_) {
      UseChannel(e);
      (original ? original_used_ : near_used_) = true;
      if (!original && in_.pixel_loop > 0 && in_.loop_writes) {
        SayAt(callee, "warning",
              "this loop changes pixels, and this one may be changed already: "
              "`original` reads the frame as it came",
              "original");
      }
    }
    const std::string read =
        std::string(original ? "gps_original(" : "gps_near(") + at + ")[gps_" +
        e.text + "]";
    if (ChannelAlways(e.text)) return {Type::kInt, "int64_t{" + read + "}"};
    return {Type::kInt,
            "(gps_" + e.text + " >= 0 ? int64_t{" + read + "} : int64_t{0})"};
  }

  Value ObjectMember(const Expr& e, const std::string& object) {
    static const std::map<std::string, Type> kMembers{
        {"label", Type::kText}, {"confidence", Type::kFloat},
        {"id", Type::kInt},     {"source", Type::kInt},
        {"left", Type::kInt},   {"top", Type::kInt},
        {"width", Type::kInt},  {"height", Type::kInt}};
    const auto it = kMembers.find(e.text);
    if (it != kMembers.end()) return {it->second, object + "." + e.text};
    if (e.text == "pixels" && shape_->param == Type::kFrame) {
      Bad(e,
          "pixels() is walked by a for: `for p in " + object + ".pixels():`");
      return {};
    }
    std::vector<std::string> names;
    for (const auto& [name, type] : kMembers) names.push_back(name);
    Bad(e,
        "an object has label, confidence (0 to 1), id (its number while it is "
        "tracked), left, top, width, height, source (its camera)" +
            std::string(shape_->param == Type::kFrame ? " and pixels()" : ""),
        Closest(e.text, names));
    return {};
  }

  Value CallValue(const Expr& e) {
    const Expr& callee = *e.args[0];
    std::vector<Value> args;
    if (const auto of_list = ListCall(e)) {
      if (!of_list->cpp.empty() && callee.text != "pop") {
        Bad(e, "`" + callee.text + "` stands on a line of its own");
      }
      if (callee.text == "pop") ListNamed(*callee.args[0])->read = true;
      return *of_list;
    }
    if (OfFrame(e)) {
      SayOnePixel(callee, in_.param);
      return {};
    }
    if (callee.kind == Expr::Kind::kMember) {
      if (callee.text == "pixels" && e.args.size() == 1 &&
          callee.args[0]->kind == Expr::Kind::kName &&
          callee.args[0]->text == in_.param && shape_->param == Type::kFrame) {
        return {Type::kPixels, ""};
      }
      if (callee.text == "pixels" && e.args.size() == 1 &&
          callee.args[0]->kind == Expr::Kind::kName &&
          IsObject(callee.args[0]->text) && shape_->param == Type::kFrame) {
        return {Type::kPixels, callee.args[0]->text};  // its own
      }
      if (callee.text == "objects" && e.args.size() == 1 &&
          callee.args[0]->kind == Expr::Kind::kName &&
          callee.args[0]->text == in_.param && FindsObjects(*shape_)) {
        return {Type::kObjects, ""};
      }
      if (callee.text == "samples" && e.args.size() == 1 &&
          callee.args[0]->kind == Expr::Kind::kName &&
          callee.args[0]->text == in_.param && shape_->param == Type::kAudio) {
        return {Type::kSamples, ""};
      }
      const Value v = MemberValue(callee);
      if (v.type != Type::kError) {
        Bad(e, "`" + callee.text + "` is not a function: leave out the ( )");
      }
      return {};
    }
    if (callee.kind == Expr::Kind::kName && functions_.count(callee.text)) {
      Function& f = functions_[callee.text];
      const Value v = OwnCall(e, f);
      if (!v.cpp.empty() && !f.gives) {
        Bad(e, "`" + callee.text +
                   "` gives nothing back: end it with `return` and a value, or "
                   "call it on a line of its own");
      }
      return v;
    }
    if (callee.kind != Expr::Kind::kName || !IsFunction(callee.text) ||
        Find(callee.text) != nullptr) {
      const Value v = Eval(callee);
      if (v.type != Type::kError) {
        Bad(e, std::string(Words(v.type)) + " cannot be called");
      }
      return {};
    }
    const std::string& f = callee.text;
    for (size_t i = 1; i < e.args.size(); ++i) args.push_back(Eval(*e.args[i]));
    for (const Value& a : args) {
      if (a.type == Type::kError) return {};
    }
    auto count = [&](size_t least, size_t most, const char* how) {
      if (args.size() < least || args.size() > most) {
        Bad(e, "`" + f + "` takes " + how);
        return false;
      }
      return true;
    };
    auto numbers = [&]() {
      for (size_t i = 0; i < args.size(); ++i) {
        if (!Number(args[i].type)) {
          Bad(*e.args[i + 1],
              "`" + f + "` works on numbers, not " + Words(args[i].type));
          return false;
        }
      }
      return true;
    };
    auto widest = [&]() {
      for (const Value& a : args) {
        if (a.type == Type::kFloat) return Type::kFloat;
      }
      return Type::kInt;
    };
    auto list = [&]() {
      std::string text;
      for (const Value& a : args) text += (text.empty() ? "" : ", ") + a.cpp;
      return text;
    };
    if (f == "print" || f == "log") {
      Bad(e, "`" + f + "` stands on a line of its own");
      return {};
    }
    if (f == "range") {
      Bad(e, "range(…) is walked by a for: `for i in range(10):`");
      return {};
    }
    if (f == "len" || f == "sum" ||
        ((f == "min" || f == "max") && args.size() == 1)) {
      if (!count(1, 1, f == "len" ? "a list or a text" : "a list")) return {};
      const Value& a = args[0];
      if (f == "len" && (IsList(a.type) || a.type == Type::kText)) {
        return {Type::kInt, "static_cast<int64_t>(" + a.cpp + ".size())"};
      }
      const Type held = Held(a.type);
      if (f == "len" || !IsList(a.type) ||
          (held != Type::kError && !Number(held))) {
        Bad(*e.args[1],
            "`" + f + "` works on " +
                (f == "len"   ? "a list or a text"
                 : f == "sum" ? "a list of numbers"
                              : "two numbers or more, or on a list of them") +
                ", not " + Words(a.type));
        return {};
      }
      includes_.insert(kLists);
      return {held, std::string("gps::elem::list") +
                        (f == "sum"   ? "Sum("
                         : f == "min" ? "Least("
                                      : "Most(") +
                        a.cpp + ")"};
    }
    if (f == "clamp") {
      if (!count(3, 3, "three numbers: clamp(value, lowest, highest)") ||
          !numbers()) {
        return {};
      }
      includes_.insert("<algorithm>");
      const Type t = widest();
      return {t, std::string("std::clamp<") + CppType(t) + ">(" + list() + ")"};
    }
    if (f == "min" || f == "max") {
      if (!count(2, 16, "two numbers or more") || !numbers()) return {};
      includes_.insert("<algorithm>");
      const Type t = widest();
      return {t, "std::" + f + "<" + CppType(t) + ">({" + list() + "})"};
    }
    if (!count(1, 1, "one number") || !numbers()) return {};
    const Value& a = args[0];
    if (f == "abs") {
      includes_.insert("<cmath>");
      includes_.insert("<cstdlib>");
      return {a.type, "std::abs(" + a.cpp + ")"};
    }
    if (f == "int") return {Type::kInt, "static_cast<int64_t>(" + a.cpp + ")"};
    if (f == "float") {
      return {Type::kFloat, "static_cast<double>(" + a.cpp + ")"};
    }
    includes_.insert("<cmath>");
    if (f == "round") {
      return {Type::kInt, "static_cast<int64_t>(std::llround(" + a.cpp + "))"};
    }
    return {Type::kFloat,
            "std::sqrt(static_cast<double>(" + a.cpp + "))"};  // sqrt
  }

  Value UnaryValue(const Expr& e) {
    const Value a = Eval(*e.args[0]);
    if (a.type == Type::kError) return {};
    if (e.text == "not") {
      if (a.type != Type::kBool) {
        Bad(e, "`not` turns True or False around, not " +
                   std::string(Words(a.type)));
        return {};
      }
      return {Type::kBool, "(!" + a.cpp + ")"};
    }
    if (!Number(a.type)) {
      Bad(e, "a minus goes before a number, not " + std::string(Words(a.type)));
      return {};
    }
    return {a.type, "(-" + a.cpp + ")"};
  }

  Value BinaryValue(const Expr& e) {
    const Value a = Eval(*e.args[0]);
    const Value b = Eval(*e.args[1]);
    if (a.type == Type::kError || b.type == Type::kError) return {};
    const std::string& op = e.text;
    const std::string both =
        std::string(Words(a.type)) + " and " + Words(b.type);
    if (op == "in" || op == "not in") {
      const Type held = HeldBy(b.type);
      if (!IsList(b.type)) {
        Bad(e, "`" + op + "` looks for a value in a list, not in " +
                   Words(b.type));
        return {};
      }
      if (held != Type::kError && held != a.type &&
          !(Number(held) && Number(a.type))) {
        Bad(e, std::string(Words(a.type)) + " is never in " + Words(b.type));
        return {};
      }
      if (ListOf(a.type) == Type::kError) {
        Bad(*e.args[0], std::string(Words(a.type)) + " is never in a list");
        return {};
      }
      includes_.insert(kLists);
      // A list nothing is put in is one of numbers, and has none.
      const bool none = held == Type::kError && !Number(a.type);
      return {Type::kBool,
              std::string(op == "in" ? "" : "!") +
                  (none ? "gps::elem::listHas(" + b.cpp + ", 0)"
                        : "gps::elem::listHas(" + b.cpp + ", " + a.cpp + ")")};
    }
    if (op == "and" || op == "or") {
      if (a.type != Type::kBool || b.type != Type::kBool) {
        Bad(e,
            "`" + op + "` joins two conditions (True or False), not " + both);
        return {};
      }
      return {Type::kBool,
              "(" + a.cpp + (op == "and" ? " && " : " || ") + b.cpp + ")"};
    }
    if (op == "==" || op == "!=" || op == "<" || op == ">" || op == "<=" ||
        op == ">=") {
      const bool same = (Number(a.type) && Number(b.type)) || a.type == b.type;
      const bool ordered = Number(a.type) && Number(b.type);
      if (!same || (!ordered && op != "==" && op != "!=") ||
          a.type == Type::kPixels || a.type == Type::kRange || IsList(a.type)) {
        Bad(e, "cannot compare " + both + " with `" + op + "`");
        return {};
      }
      return {Type::kBool, "(" + a.cpp + " " + op + " " + b.cpp + ")"};
    }
    if (op == "/" && e.args[1]->kind == Expr::Kind::kNumber &&
        e.args[1]->text.find_first_not_of("0.") == std::string::npos) {
      Bad(*e.args[1], "a division by zero");
      return {};
    }
    const Type t =
        Arithmetic(op == "//" || op == "%" ? "*" : op, a.type, b.type);
    if (t == Type::kError) {
      Bad(e, "cannot use `" + op + "` with " + both);
      return {};
    }
    if (op == "/") {
      return {t, "(static_cast<double>(" + a.cpp + ") / static_cast<double>(" +
                     b.cpp + "))"};
    }
    if (op == "//" || op == "%") {
      if (t == Type::kInt) {
        (op == "//" ? floordiv_ : mod_) = true;
        return {t, std::string(op == "//" ? "gps_floordiv(" : "gps_mod(") +
                       a.cpp + ", " + b.cpp + ")"};
      }
      includes_.insert("<cmath>");
      return {t, op == "//" ? "std::floor(" + a.cpp + " / " + b.cpp + ")"
                            : "std::fmod(" + a.cpp + ", " + b.cpp + ")"};
    }
    return {t, "(" + a.cpp + " " + op + " " + b.cpp + ")"};
  }

  // ---- statements ----

  std::string Pad(int depth) const {
    return std::string(kIndent) + std::string(4 * depth, ' ');
  }

  // A comment's text as a C++ comment: a backslash at its end would join the
  // next line to it.
  static std::string CommentText(std::string text) {
    while (!text.empty() && text.back() == '\\') text.pop_back();
    return text;
  }

  bool Ends(const Stmt& s) const {
    return s.kind == Stmt::Kind::kReturn || s.kind == Stmt::Kind::kDrop ||
           s.kind == Stmt::Kind::kStop || s.kind == Stmt::Kind::kBreak ||
           s.kind == Stmt::Kind::kContinue;
  }

  std::string Block(const std::vector<Stmt>& body, int depth) {
    std::string text;
    const Stmt* last = nullptr;
    for (const Stmt& s : body) {
      if (s.kind != Stmt::Kind::kNote) {
        if (last != nullptr && Ends(*last)) {
          SayAt(s, "warning", "this line is never reached");
        }
        last = &s;
      }
      std::string cpp = Statement(s, depth);
      if (!s.note.empty()) {  // the comment comes along, on the first line
        const size_t end = cpp.find('\n');
        if (end == std::string::npos) {
          cpp = Pad(depth) + "// " + CommentText(s.note) + "\n";
        } else {
          cpp.insert(end, "  // " + CommentText(s.note));
        }
      }
      text += Tagged(cpp, s.line);
    }
    return text;
  }

  std::string Condition(const Expr& e) {
    const Value v = Eval(e);
    if (v.type != Type::kError && v.type != Type::kBool) {
      SayAt(StartOf(e), "error",
            "a condition is True or False: compare it, as `x > 0`");
    }
    return v.cpp;
  }

  std::string Statement(const Stmt& s, int depth) {
    const std::string pad = Pad(depth);
    switch (s.kind) {
      case Stmt::Kind::kPass:
        return "";
      case Stmt::Kind::kNote:
        return pad + "// " + CommentText(s.op) + "\n";
      case Stmt::Kind::kAssign:
        return Assign(s, depth);
      case Stmt::Kind::kIf: {
        std::string text;
        for (size_t i = 0; i < s.blocks.size(); ++i) {
          if (i < s.conditions.size()) {
            text += (i == 0 ? pad + "if (" : pad + "} else if (") +
                    Condition(*s.conditions[i]) + ") {\n";
          } else {
            text += pad + "} else {\n";
          }
          text += Block(s.blocks[i], depth + 1);
        }
        return text + pad + "}\n";
      }
      case Stmt::Kind::kWhile: {
        std::string text = pad + "while (" + Condition(*s.value) + ") {\n";
        ++in_.loops;
        text += Block(s.blocks[0], depth + 1);
        --in_.loops;
        return text + pad + "}\n";
      }
      case Stmt::Kind::kFor:
        return For(s, depth);
      case Stmt::Kind::kBreak:
      case Stmt::Kind::kContinue:
        if (in_.loops == 0) {
          SayAt(s, "error",
                std::string("`") +
                    (s.kind == Stmt::Kind::kBreak ? "break" : "continue") +
                    "` belongs inside a for or a while");
          return "";
        }
        if (s.kind == Stmt::Kind::kBreak && in_.pixel_loop == in_.loops) {
          return pad + "goto gps_done" + std::to_string(in_.pixel_label) +
                 ";\n";
        }
        return pad +
               (s.kind == Stmt::Kind::kBreak ? "break;\n" : "continue;\n");
      case Stmt::Kind::kReturn:
        return Return(s, pad);
      case Stmt::Kind::kDrop:
        if (function_ != nullptr && *shape_->no_drop == '\0') {
          SayAt(s, "error",
                "`drop` is the hook's: give back True or False, and drop "
                "there");
          return "";
        }
        if (*shape_->no_drop != '\0') {
          SayAt(s, "error", shape_->no_drop);
          return "";
        }
        return pad + "return GST_FLOW_OK;  // dropped\n";
      case Stmt::Kind::kStop:
        if (kind_ != Archetype::kSource) {
          SayAt(s, "error",
                "`stop` ends a source's stream; other elements end when "
                "their input ends");
          return "";
        }
        if (function_ != nullptr) {
          SayAt(s, "error",
                "`stop` is the hook's: give back True or False, and stop "
                "there");
          return "";
        }
        return pad + "return GST_FLOW_EOS;  // the end of the stream\n";
      case Stmt::Kind::kCpp: {
        std::string text;
        int number = s.line;
        for (const std::string& line : s.lines) {
          text += kTagOpen + std::to_string(++number) + kTagClose +
                  (line.empty() ? "" : pad + line) + "\n";
          MarkWordsIn(line);
        }
        return text;
      }
      case Stmt::Kind::kExpr:
        return Expression(s, depth);
    }
    return "";
  }

  std::string Return(const Stmt& s, const std::string& pad) {
    if (function_ == nullptr) {
      if (s.value != nullptr) {
        SayAt(StartOf(*s.value), "error",
              "`return` stands alone in a hook: it ends the work; what goes on "
              "is decided by the kind");
      }
      return pad + shape_->end + "\n";
    }
    if (s.value == nullptr) {
      if (function_->gives) {
        SayAt(s, "error",
              "`" + function_->top->name +
                  "` gives a value back elsewhere: this `return` needs one "
                  "too");
      }
      return pad + "return;\n";
    }
    const Value v = Eval(*s.value);
    if (Item(v.type) || IsList(v.type)) {
      SayAt(StartOf(*s.value), "error",
            std::string(Words(v.type)) + " cannot be given back" +
                (IsList(v.type) ? ": give the function the list, and let it "
                                  "change that one"
                                : ""));
    }
    return pad + "return " + v.cpp + ";\n";
  }

  // Names a cpp block mentions count as used.
  void MarkWordsIn(const std::string& line) {
    size_t i = 0;
    while (i < line.size()) {
      if (std::isalpha(static_cast<unsigned char>(line[i])) || line[i] == '_') {
        size_t j = i;
        while (j < line.size() &&
               (std::isalnum(static_cast<unsigned char>(line[j])) ||
                line[j] == '_')) {
          ++j;
        }
        const std::string word = line.substr(i, j - i);
        if (Local* local = Find(word)) {
          local->read = local->in_cpp = true;
          in_.assigned.insert(word);
        }
        if (auto f = functions_.find(word); f != functions_.end()) {
          f->second.called = f->second.in_cpp = true;
          (function_ == nullptr ? hook_calls_ : function_->calls).insert(word);
        }
        if (properties_.count(word)) used_properties_.insert(word);
        i = j;
      } else {
        ++i;
      }
    }
  }

  std::string Expression(const Stmt& s, int depth) {
    const Expr& e = *s.value;
    if (e.kind == Expr::Kind::kCall && e.args[0]->kind == Expr::Kind::kName &&
        (e.args[0]->text == "print" || e.args[0]->text == "log")) {
      const bool print = e.args[0]->text == "print";
      if (in_.pixel_loop > 0 && report_) {
        SayAt(
            s, "warning",
            "`" + e.args[0]->text +
                "` inside a pixel loop runs for every pixel: it is very slow");
      }
      const std::string pad = Pad(depth);
      std::string text = pad + "{\n" + pad + "    std::string gps_line;\n";
      for (size_t i = 1; i < e.args.size(); ++i) {
        const Value v = Eval(*e.args[i]);
        std::string piece;
        if (v.type == Type::kText) {
          piece = v.cpp;
        } else if (Number(v.type)) {
          piece = "std::to_string(" + v.cpp + ")";
        } else if (v.type == Type::kBool) {
          piece = "std::string(" + v.cpp + " ? \"True\" : \"False\")";
        } else if (IsList(v.type)) {
          includes_.insert(kLists);
          piece = "gps::elem::listText(" + v.cpp + ")";
        } else if (v.type != Type::kError && report_) {
          SayAt(*e.args[i], "error",
                std::string(Words(v.type)) + " cannot be written out");
        }
        if (i > 1) text += pad + "    gps_line += \" \";\n";
        text += pad + "    gps_line += " + piece + ";\n";
      }
      text += pad + (print ? "    g_print(\"%s\\n\", gps_line.c_str());\n"
                           : "    GST_INFO(\"%s\", gps_line.c_str());\n");
      return text + pad + "}\n";
    }
    if (e.kind == Expr::Kind::kCall && e.args[0]->kind == Expr::Kind::kName &&
        functions_.count(e.args[0]->text)) {
      return Pad(depth) + OwnCall(e, functions_[e.args[0]->text]).cpp + ";\n";
    }
    if (e.kind == Expr::Kind::kCall) {
      if (const auto of_list = ListCall(e)) {
        const bool takes = e.args[0]->text == "pop";
        return of_list->cpp.empty() ? ""
                                    : Pad(depth) + (takes ? "(void)" : "") +
                                          of_list->cpp + ";\n";
      }
    }
    const Value v = Eval(e);
    if (v.type != Type::kError && report_) {
      SayAt(s, "warning", "this line works out a value and drops it");
    }
    return "";
  }

  std::string Assign(const Stmt& s, int depth) {
    const std::string pad = Pad(depth);
    const Expr& target = *s.target;
    if (target.kind == Expr::Kind::kMember && IsChannel(target.text) &&
        target.args[0]->kind == Expr::Kind::kName &&
        target.args[0]->text == in_.pixel_var && in_.walk == Type::kPixel) {
      channels_.try_emplace(
          target.text,
          std::make_pair(StartOf(target).line, StartOf(target).column));
    }
    const Value v = Eval(*s.value);
    if (target.kind != Expr::Kind::kName &&
        target.kind != Expr::Kind::kMember &&
        target.kind != Expr::Kind::kIndex) {
      return "";  // `1 = 0`: the parser said it
    }
    if (target.kind == Expr::Kind::kName) {
      const std::string& n = target.text;
      if (properties_.count(n)) {
        SayAt(target, "error",
              "`" + n +
                  "` is a property: it is set from outside the element "
                  "(gst-launch, the inspector); copy it into a name of your "
                  "own to change it",
              "my_" + n + " = " + n);
        return "";
      }
      if (n == in_.param || n == in_.pixel_var || IsObject(n) || Taken(n) ||
          functions_.count(n)) {
        SayAt(target, "error", "`" + n + "` cannot be given a value");
        return "";
      }
      if (CppReserved(n)) {
        SayAt(target, "error",
              "`" + n + "` is a name C++ or the studio keeps for itself");
        return "";
      }
      Local* local = Find(n);
      if (local == nullptr || v.type == Type::kError) return "";
      if (Item(v.type)) {
        SayAt(*s.value, "error",
              std::string(Words(v.type)) + " cannot be kept in a name" +
                  (v.type == Type::kPixels || v.type == Type::kSamples ||
                           v.type == Type::kObjects
                       ? ": go through it, `for one in " +
                             script::PrintValue(*s.value) + ":`"
                       : ""));
        return "";
      }
      if (IsList(v.type) && s.value->kind != Expr::Kind::kList) {
        SayAt(*s.value, "error",
              "a list keeps its own name: use `" + s.value->text +
                  "`, or add its values one by one: `for one in " +
                  script::PrintValue(*s.value) + ":`");
        in_.assigned.insert(n);  // said once
        local->in_cpp = true;
        return "";
      }
      if (s.op != "=") {
        if (in_.locals.count(n) && !in_.assigned.count(n)) {
          SayAt(target, "warning",
                "`" + n + "` may be used before it is given a value");
        }
        if (in_.locals.count(n)) local->read = true;
        if (local->type == Type::kError) {
          SayAt(target, "error",
                "`" + n + "` has no value yet: give it one first, `" + n +
                    " = 0`");
          return "";
        }
        if (Arithmetic(s.op.substr(0, 1), local->type, v.type) ==
            Type::kError) {
          SayAt(s, "error",
                "cannot use `" + s.op + "` with " + Words(local->type) +
                    " and " + Words(v.type));
          return "";
        }
      }
      in_.assigned.insert(n);
      if (IsList(v.type)) {
        return pad + n + " = " + ListCpp(*s.value, local->type) + ";\n";
      }
      return pad + n + " " + s.op + " " + v.cpp + ";\n";
    }
    if (target.kind == Expr::Kind::kIndex) return PutInList(s, v, pad);
    if (OfFrame(*target.args[0])) return PutPlace(s, v, pad);
    // a member
    const Expr& object = *target.args[0];
    const std::string& m = target.text;
    if (object.kind == Expr::Kind::kName && object.text == in_.pixel_var &&
        !in_.pixel_var.empty() && in_.walk == Type::kSample) {
      if (m != "value") {
        if (MemberValue(target).type != Type::kError) {
          SayAt(StartOf(target), "error",
                "a sample's place is where the loop is: only its value can be "
                "changed");
        }
        return "";
      }
      if (v.type == Type::kError) return "";
      if (!Number(v.type)) {
        SayAt(*s.value, "error",
              "a sample's value is a number from -1 to 1, not " +
                  std::string(Words(v.type)));
        return "";
      }
      std::string value = v.cpp;
      if (s.op != "=") {
        value = "gps_get(gps_at) " + s.op.substr(0, 1) + " (" + v.cpp + ")";
      }
      return pad + "gps_put(gps_at, " + value + ");\n";
    }
    if (object.kind == Expr::Kind::kName && object.text == in_.pixel_var &&
        !in_.pixel_var.empty()) {
      if (m == "x" || m == "y") {
        SayAt(StartOf(target), "error",
              "a pixel's place is where the loop is: it cannot be changed");
        return "";
      }
      if (!IsChannel(m)) {
        (void)MemberValue(target);
        return "";
      }
      if (v.type == Type::kError) return "";
      if (!Number(v.type)) {
        SayAt(*s.value, "error",
              "a channel holds a number from 0 to 255, not " +
                  std::string(Words(v.type)));
        return "";
      }
      channels_.try_emplace(
          m, std::make_pair(StartOf(target).line, StartOf(target).column));
      sat_ = true;
      const std::string at = object.text + "[gps_" + m + "]";
      std::string value = v.cpp;
      if (s.op == "/=") {
        value = "static_cast<double>(" + at + ") / static_cast<double>(" +
                v.cpp + ")";
      } else if (s.op != "=") {
        value = "int64_t{" + at + "} " + s.op.substr(0, 1) + " (" + v.cpp + ")";
      }
      const std::string line = at + " = gps_sat(" + value + ");\n";
      return pad +
             (ChannelAlways(m) ? line : "if (gps_" + m + " >= 0) " + line);
    }
    if (object.kind == Expr::Kind::kName && object.text == in_.param &&
        !in_.param.empty() && shape_->param == Type::kBuffer &&
        (m == "pts" || m == "duration")) {
      if (v.type == Type::kError) return "";
      if (v.type != Type::kInt) {
        SayAt(*s.value, "error",
              "a time is a whole number of nanoseconds (-1: none)");
        return "";
      }
      std::string value = v.cpp;
      if (s.op != "=") {
        value = MemberValue(target).cpp + " " + s.op.substr(0, 1) + " (" +
                v.cpp + ")";
      }
      const std::string g = shape_->given;
      const std::string setter = m == "pts" ? "setPts" : "setDuration";
      return pad + "{\n" + pad + "    const int64_t gps_value = " + value +
             ";\n" + pad + "    " + g + "." + setter +
             "(gps_value < 0 ? GST_CLOCK_TIME_NONE : "
             "static_cast<GstClockTime>(gps_value));\n" +
             pad + "}\n";
    }
    if (MemberValue(target).type != Type::kError) {
      SayAt(StartOf(target), "error",
            "`" + object.text + "." + m + "` can be read, not changed");
    }
    return "";
  }

  // `seen[0] = 3`
  std::string PutInList(const Stmt& s, const Value& v, const std::string& pad) {
    const Expr& target = *s.target;
    const Value now = IndexValue(target);
    if (now.type == Type::kError || v.type == Type::kError) return "";
    const Expr& name = *target.args[0];
    if (ListNamed(name) == nullptr) {
      SayAt(StartOf(target), "error", "only a list with a name can be changed");
      return "";
    }
    const bool plain = s.op == "=";
    const Type t =
        plain ? v.type : Arithmetic(s.op.substr(0, 1), now.type, v.type);
    if (t == Type::kError ||
        (t != now.type && !(Number(t) && Number(now.type)))) {
      SayAt(*s.value, "error",
            "`" + name.text + "` is " + Words(ListOf(now.type)) + ": " +
                Words(v.type) + " cannot go in it");
      return "";
    }
    std::string value = v.cpp;
    if (s.op == "/=") {
      value = "static_cast<double>(" + now.cpp + ") / static_cast<double>(" +
              v.cpp + ")";
    } else if (!plain) {
      value = now.cpp + " " + s.op.substr(0, 1) + " (" + v.cpp + ")";
    }
    return pad + "gps::elem::listPut(" + name.text + ", " +
           Eval(*target.args[1]).cpp + ", " + value + ");\n";
  }

  // `f.pixel(x, y).r = 255`
  std::string PutPlace(const Stmt& s, const Value& v, const std::string& pad) {
    const Expr& target = *s.target;
    const Expr& call = *target.args[0];
    const Expr& callee = *call.args[0];
    if (callee.text == "original") {
      SayAt(callee, "error",
            "`original` is the frame as it came: `pixel` is the one to change",
            "pixel");
      return "";
    }
    if (!IsChannel(target.text)) {
      (void)PlaceMember(target);
      return "";
    }
    const std::string at = PlaceOf(call);
    if (at.empty() || v.type == Type::kError) return "";
    if (!Number(v.type)) {
      SayAt(*s.value, "error",
            "a channel holds a number from 0 to 255, not " +
                std::string(Words(v.type)));
      return "";
    }
    UseChannel(target);
    sat_ = spot_used_ = true;
    const std::string to = "gps_to[gps_" + target.text + "]";
    std::string value = v.cpp;
    if (s.op == "/=") {
      value = "static_cast<double>(" + to + ") / static_cast<double>(" + v.cpp +
              ")";
    } else if (s.op != "=") {
      value = "int64_t{" + to + "} " + s.op.substr(0, 1) + " (" + v.cpp + ")";
    }
    return pad + "if (uint8_t* gps_to = gps_spot(" + at +
           "); gps_to != nullptr" +
           (ChannelAlways(target.text) ? ""
                                       : " && gps_" + target.text + " >= 0") +
           ") " + to + " = gps_sat(" + value + ");\n";
  }

  // A step of this body gives this pixel a colour.
  static bool Writes(const std::vector<Stmt>& body, const std::string& pixel) {
    return std::any_of(body.begin(), body.end(), [&](const Stmt& s) {
      return (s.kind == Stmt::Kind::kAssign &&
              s.target->kind == Expr::Kind::kMember &&
              s.target->args[0]->kind == Expr::Kind::kName &&
              s.target->args[0]->text == pixel) ||
             std::any_of(s.blocks.begin(), s.blocks.end(),
                         [&](const auto& b) { return Writes(b, pixel); });
    });
  }

  std::string For(const Stmt& s, int depth) {
    const std::string pad = Pad(depth);
    const Expr& what = *s.value;
    if (IsWalk(what)) {
      const Value v = CallValue(what);
      if (v.type == Type::kObjects) return ForObjects(s, depth);
      if (v.type != Type::kPixels && v.type != Type::kSamples) return "";
      const bool samples = v.type == Type::kSamples;
      const char* item = samples ? "sample" : "pixel";
      if (!in_.pixel_var.empty()) {
        SayAt(s, "error",
              std::string("a ") + item + " loop cannot be inside another one");
        return "";
      }
      if (Find(s.op) != nullptr || functions_.count(s.op) ||
          properties_.count(s.op) || s.op == in_.param || IsObject(s.op) ||
          CppReserved(s.op)) {
        SayAt(
            s, "error",
            "`" + s.op + "` is taken: give the " + item + " a name of its own");
        return "";
      }
      (samples ? samples_used_ : pixels_used_) = true;
      if (samples && samples_line_ == 0) {
        samples_line_ = s.line;
        samples_column_ = s.column;
      } else if (!samples && pixels_line_ == 0) {
        pixels_line_ = s.line;
        pixels_column_ = s.column;
      }
      const int label = ++labels_;
      in_.pixel_var = s.op;
      in_.walk = samples ? Type::kSample : Type::kPixel;
      ++in_.loops;
      const int outer_loop = in_.pixel_loop;
      const int outer_label = in_.pixel_label;
      in_.pixel_loop = in_.loops;
      in_.pixel_label = label;
      in_.loop_writes = !samples && Writes(s.blocks[0], s.op);
      const bool guard = samples || Guarded();
      const std::string inner = Block(s.blocks[0], depth + 2 + (guard ? 1 : 0));
      const bool breaks = inner.find("goto gps_done" + std::to_string(label) +
                                     ";") != std::string::npos;
      in_.loop_writes = false;
      in_.pixel_loop = outer_loop;
      in_.pixel_label = outer_label;
      --in_.loops;
      in_.pixel_var.clear();
      in_.walk = Type::kPixel;
      const std::string& g = shape_->given;
      std::string text;
      std::string p = pad;
      if (guard) {
        text += pad + (samples ? "if (gps_f32 || gps_s16) {\n"
                               : "if (gps_known) {\n");
        p = Pad(depth + 1);
      }
      if (samples) {
        text +=
            p + "for (int gps_i = 0; gps_i < " + g + ".samples(); ++gps_i) {\n";
        text += p + "    for (int gps_c = 0; gps_c < " + g +
                ".channels(); ++gps_c) {\n";
        text += p + "        [[maybe_unused]] const int gps_at = gps_i * " + g +
                ".channels() + gps_c;\n";
        text += inner;
        text += p + "    }\n" + p + "}\n";
        if (breaks) text += p + "gps_done" + std::to_string(label) + ":;\n";
        if (guard) text += pad + "}\n";
        return text;
      }
      std::string x0 = "0", y0 = "0", x1 = g + ".width()", y1 = g + ".height()";
      if (!v.cpp.empty()) {  // an object's: the part of it in the frame
        const auto edge = [&](const char* at, const char* size,
                              const std::string& most) {
          return "static_cast<int>(std::clamp<int64_t>(" + v.cpp + "." + at +
                 (*size == '\0' ? "" : " + " + v.cpp + "." + size) + ", 0, " +
                 most + "))";
        };
        const std::string n = std::to_string(label);
        text += p + "const int gps_left" + n + " = " + edge("left", "", x1) +
                ", gps_right" + n + " = " + edge("left", "width", x1) + ";\n" +
                p + "const int gps_top" + n + " = " + edge("top", "", y1) +
                ", gps_bottom" + n + " = " + edge("top", "height", y1) + ";\n";
        x0 = "gps_left" + n;
        x1 = "gps_right" + n;
        y0 = "gps_top" + n;
        y1 = "gps_bottom" + n;
      }
      text +=
          p + "for (int gps_y = " + y0 + "; gps_y < " + y1 + "; ++gps_y) {\n";
      text += p + "    uint8_t* gps_row = " + g + ".row(0, gps_y);\n";
      text += p + "    for (int gps_x = " + x0 + "; gps_x < " + x1 +
              "; ++gps_x) {\n";
      text += p + "        [[maybe_unused]] uint8_t* " + s.op +
              " = gps_row + gps_x * " + g + ".pixelStride(0);\n";
      text += inner;
      text += p + "    }\n" + p + "}\n";
      if (breaks) text += p + "gps_done" + std::to_string(label) + ":;\n";
      if (guard) text += pad + "}\n";
      return text;
    }
    if (what.kind == Expr::Kind::kCall &&
        what.args[0]->kind == Expr::Kind::kName &&
        what.args[0]->text == "range") {
      std::vector<Value> args;
      for (size_t i = 1; i < what.args.size(); ++i) {
        args.push_back(Eval(*what.args[i]));
      }
      if (args.empty() || args.size() > 3) {
        SayAt(what, "error",
              "range takes one to three whole numbers: range(end), "
              "range(start, end, step)");
        return "";
      }
      for (size_t i = 0; i < args.size(); ++i) {
        if (args[i].type != Type::kInt && args[i].type != Type::kError) {
          SayAt(*what.args[i + 1], "error", "range counts in whole numbers");
          return "";
        }
      }
      std::string step = "1";
      bool down = false;
      if (args.size() == 3) {
        const Expr& st = *what.args[3];
        const bool literal = st.kind == Expr::Kind::kNumber ||
                             (st.kind == Expr::Kind::kUnary && st.text == "-" &&
                              st.args[0]->kind == Expr::Kind::kNumber);
        if (!literal || args[2].cpp == "0" || args[2].cpp == "(-0)") {
          SayAt(st, "error",
                "a range's step is a whole number written out, not 0: "
                "range(10, 0, -1)");
          return "";
        }
        step = args[2].cpp;
        down = st.kind == Expr::Kind::kUnary;
      }
      const std::string from = args.size() == 1 ? "0" : args[0].cpp;
      const std::string to = args.size() == 1 ? args[0].cpp : args[1].cpp;
      if (Local* counter = Find(s.op)) {
        counter->read = true;
        in_.assigned.insert(s.op);
      }
      if (properties_.count(s.op) || functions_.count(s.op) ||
          s.op == in_.param || CppReserved(s.op)) {
        SayAt(s, "error",
              "`" + s.op + "` is taken: give the counter a name of its own");
        return "";
      }
      const std::string end = "gps_end" + std::to_string(++labels_);
      ++in_.loops;
      const std::string inner = Block(s.blocks[0], depth + 2);
      --in_.loops;
      return pad + "{\n" + pad + "    const int64_t " + end + " = " + to +
             ";\n" + pad + "    for (" + s.op + " = " + from + "; " + s.op +
             (down ? " > " : " < ") + end + "; " + s.op + " += " + step +
             ") {\n" + inner + pad + "    }\n" + pad + "}\n";
    }
    const Value v = Eval(what);
    if (IsList(v.type)) return ForList(s, v, depth);
    if (v.type != Type::kError) {
      SayAt(what, "error",
            "a for walks a range(…), a list or a frame's pixels(): `for p in "
            "f.pixels():`");
    }
    return "";
  }

  std::string ForList(const Stmt& s, const Value& list, int depth) {
    const std::string pad = Pad(depth);
    if (properties_.count(s.op) || functions_.count(s.op) ||
        s.op == in_.param || s.op == in_.pixel_var || IsObject(s.op) ||
        CppReserved(s.op)) {
      SayAt(s, "error",
            "`" + s.op + "` is taken: give the value a name of its own");
      return "";
    }
    if (Local* value = Find(s.op)) {
      value->read = true;
      in_.assigned.insert(s.op);
    }
    const std::string n = std::to_string(++labels_);
    ++in_.loops;
    const std::string inner = Block(s.blocks[0], depth + 2);
    --in_.loops;
    // Counted, not iterated: its steps may add to the list or take from it.
    return pad + "{\n" + pad + "    auto&& gps_list" + n + " = " + list.cpp +
           ";\n" + pad + "    for (size_t gps_n" + n + " = 0; gps_n" + n +
           " < gps_list" + n + ".size(); ++gps_n" + n + ") {\n" + pad +
           "        " + s.op + " = gps_list" + n + "[gps_n" + n + "];\n" +
           inner + pad + "    }\n" + pad + "}\n";
  }

  std::string ForObjects(const Stmt& s, int depth) {
    if (Find(s.op) != nullptr || functions_.count(s.op) ||
        properties_.count(s.op) || s.op == in_.param || IsObject(s.op) ||
        s.op == in_.pixel_var || CppReserved(s.op)) {
      SayAt(s, "error",
            "`" + s.op + "` is taken: give the object a name of its own");
      return "";
    }
    objects_used_ = true;
    in_.objects.push_back(s.op);
    ++in_.loops;
    const std::string inner = Block(s.blocks[0], depth + 1);
    --in_.loops;
    in_.objects.pop_back();
    return Pad(depth) + "for ([[maybe_unused]] const auto& " + s.op +
           " : gps_found) {\n" + inner + Pad(depth) + "}\n";
  }

  // Says once, on the terminal, that buffers in this format go on unchanged:
  // the element would look as if it did nothing.
  std::string Unread(const std::string& format) const {
    return " {\n" + std::string(kIndent) +
           "        static const bool gps_told = [&] {\n" + kIndent +
           "            g_printerr(\"" + id_ +
           ": it does not read %s, so nothing is changed\\n\", " + format +
           ");\n" + kIndent + "            return true;\n" + kIndent +
           "        }();\n" + kIndent + "        (void)gps_told;\n" + kIndent +
           "    }";
  }

  // Frames in a format pixels() cannot read go on unchanged.
  bool Guarded() const { return formats_.empty() || !AllFormatsKnown(); }

  bool AllFormatsKnown() const {
    for (const std::string& f : formats_) {
      bool known = false;
      for (const Layout& l : kLayouts) known = known || f == l.name;
      if (!known) return false;
    }
    return true;
  }

  const Tree& tree_;
  std::vector<ScriptProblem> problems_;
  std::string id_;  // the element's
  Archetype kind_;
  const HookShape* shape_ = nullptr;
  std::map<std::string, const Property*> properties_;
  std::vector<std::string> formats_;
  Scope in_;                      // the body being read
  Function* function_ = nullptr;  // whose it is; the hook's: nullptr
  std::map<std::string, Function> functions_;
  std::set<std::string> hook_calls_;
  std::map<std::string, Local> kept_;
  std::map<std::string, const Top*> kept_at_;
  std::vector<std::pair<std::string, std::string>> kept_first_;  // and its C++
  std::set<std::string> used_properties_, includes_;
  std::map<std::string, std::pair<int, int>> channels_;  // used: first place
  bool report_ = true, sat_ = false, mod_ = false, floordiv_ = false;
  bool pixels_used_ = false, samples_used_ = false, objects_used_ = false;
  // One pixel by its place: read, written, read as it came.
  bool near_used_ = false, spot_used_ = false, original_used_ = false;
  int samples_line_ = 0, samples_column_ = 0;
  int pixels_line_ = 0, pixels_column_ = 0, labels_ = 0;
};

}  // namespace

bool IsFunction(std::string_view name) {
  return std::find(std::begin(kFunctions), std::end(kFunctions), name) !=
         std::end(kFunctions);
}
bool IsListMethod(std::string_view name) {
  return std::find(std::begin(kListMethods), std::end(kListMethods), name) !=
         std::end(kListMethods);
}
bool IsPlace(const Expr& e) {
  return e.kind == Expr::Kind::kCall &&
         e.args[0]->kind == Expr::Kind::kMember &&
         (e.args[0]->text == "pixel" || e.args[0]->text == "original") &&
         e.args[0]->args[0]->kind == Expr::Kind::kName;
}

CompiledScript Translate(const Spec& spec, const Tree& tree,
                         std::vector<ScriptProblem> problems) {
  return Translator(spec, tree, std::move(problems)).Run();
}

}  // namespace gps::forge::script
