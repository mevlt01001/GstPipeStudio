// blocks.cc – see blocks.h: the script's tree written as blocks, and blocks
// read back into a tree that forge.script writes as the script.
// SPDX-License-Identifier: MIT

#include "forge/blocks/blocks.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/script.h"
#include "forge/script/tree.h"
#include "forge/spec/spec.h"
#include "json/json.h"

namespace gps::forge {
namespace {

using script::Expr;
using script::Role;
using script::Stmt;
using script::Top;
using script::Tree;

const char* const kAssignOps[]{"=", "+=", "-=", "*=", "/="};
const char* const kBinaryOps[]{"or", "and", "==", "!=",    "<", "<=",
                               ">",  ">=",  "+",  "-",     "*", "/",
                               "//", "%",   "in", "not in"};

template <size_t N>
bool OneOf(const std::string& text, const char* const (&all)[N]) {
  return std::find(std::begin(all), std::end(all), text) != std::end(all);
}

bool Boolean(const Expr& e) {
  if (e.kind == Expr::Kind::kBool) return true;
  if (e.kind == Expr::Kind::kUnary) return e.text == "not";
  if (e.kind != Expr::Kind::kBinary) return false;
  return e.text != "+" && e.text != "-" && e.text != "*" && e.text != "/" &&
         e.text != "//" && e.text != "%";
}

// ---- a block's sentence. "{a/b}" stands for the slot at that pointer, from
// the block.

// A list's value by its place, none: the last. The first and the last are said
// so; the slot is there for the others.
std::string PlacePhrase(const Expr* place, const std::string& slot,
                        const std::string& list) {
  if (place == nullptr || (place->kind == Expr::Kind::kUnary &&
                           place->text == "-" && place->args[0]->text == "1")) {
    return "the last of " + list;
  }
  return "value " + slot + " of " + list;
}

// A call's: its words with a place for each value, or its name and brackets.
std::string CallPhrase(const Expr& e) {
  static const std::map<std::string, std::pair<size_t, const char*>> kPhrases{
      {"clamp", {3, "keep {args/0} between {args/1} and {args/2}"}},
      {"min", {2, "the smaller of {args/0} and {args/1}"}},
      {"max", {2, "the larger of {args/0} and {args/1}"}},
      {"abs", {1, "{args/0} without its sign"}},
      {"int", {1, "{args/0} as a whole number"}},
      {"float", {1, "{args/0} with a point"}},
      {"round", {1, "{args/0} rounded"}},
      {"sqrt", {1, "the square root of {args/0}"}},
      {"len", {1, "how many are in {args/0}"}},
      {"sum", {1, "the sum of {args/0}"}},
  };
  const Expr& callee = *e.args[0];
  const size_t values = e.args.size() - 1;
  if (callee.kind == Expr::Kind::kMember && callee.text == "pop" &&
      values <= 1) {
    return PlacePhrase(values == 0 ? nullptr : e.args[1].get(), "{args/0}",
                       "{callee/of}") +
           ", taken out";
  }
  if (callee.kind == Expr::Kind::kName && values == 1 &&
      (callee.text == "min" || callee.text == "max")) {  // of a list
    return callee.text == "min" ? "the smallest in {args/0}"
                                : "the largest in {args/0}";
  }
  const auto it = kPhrases.find(callee.text);
  if (callee.kind == Expr::Kind::kName && it != kPhrases.end() &&
      it->second.first == values) {
    return it->second.second;
  }
  std::string out = "{callee} (";
  for (size_t i = 0; i < values; ++i) {
    out += (i == 0 ? " {args/" : " , {args/") + std::to_string(i) + "}";
  }
  return out + " )";
}

// An operator between its two values, in words where the sign says too little.
std::string OpPhrase(const Expr& e) {
  static const std::map<std::string, std::string> kSigns{
      {"*", "×"},  {"/", "÷"},  {"==", "="},
      {"!=", "≠"}, {"<=", "≤"}, {">=", "≥"},
  };
  if (e.args.size() == 1) return e.text + " {args/0}";
  if (e.text == "%") return "what {args/0} ÷ {args/1} leaves over";
  if (e.text == "in") return "{args/1} has {args/0}";
  if (e.text == "not in") return "{args/1} does not have {args/0}";
  if (e.text == "//") return "how many times {args/1} fits in {args/0}";
  const auto it = kSigns.find(e.text);
  return "{args/0} " + (it == kSigns.end() ? e.text : it->second) + " {args/1}";
}

// "pixels", "samples" or "objects" when a for walks those; "" else.
std::string Walked(const Stmt& s) {
  const Expr& in = *s.value;
  if (s.kind != Stmt::Kind::kFor || in.kind != Expr::Kind::kCall ||
      in.args[0]->kind != Expr::Kind::kMember) {
    return "";
  }
  const std::string& walked = in.args[0]->text;
  return walked == "pixels" || walked == "samples" || walked == "objects"
             ? walked
             : "";
}

// The family of what a loop hands out one by one.
const char* FamilyOfWalk(const std::string& walked) {
  return walked == "samples"   ? "Audio"
         : walked == "objects" ? "Objects"
         : walked == "pixels"  ? "Frame"
                               : "";
}

// A loop over pixels in another one, or over objects: which pixel or object is
// meant has to be said.
bool Nested(const std::vector<Stmt>& body, bool in_items, bool in_objects) {
  return std::any_of(body.begin(), body.end(), [&](const Stmt& s) {
    const std::string walked = Walked(s);
    const bool object = walked == "objects";
    const bool item = !walked.empty() && !object;
    return (item && in_items) || (object && in_objects) ||
           std::any_of(s.blocks.begin(), s.blocks.end(), [&](const auto& b) {
             return Nested(b, in_items || item, in_objects || object);
           });
  });
}

// What a family is about, for who sees it first.
const char* AboutOf(const std::string& family) {
  static const std::map<std::string, const char*> kAbout{
      {"Frame",
       "A frame is one picture of the video. It is made of pixels, small dots, "
       "and each has some red, green and blue: 0 is none, 255 is full."},
      {"Audio",
       "Sound comes in pieces made of samples. A sample is how far the "
       "loudspeaker is pushed at one instant."},
      {"Buffer",
       "A buffer is one piece of what flows through a pipeline: a picture, a "
       "bit of sound, some bytes."},
      {"Objects",
       "What a detector found in the picture: a person, a car. Each has a "
       "label and a place. Put a detector, such as nvinfer, before your "
       "element."},
      {"Properties", "What people can set on your element from outside."},
      {"Variables", "A name that holds a value, to use it again later."},
      {"Places",
       "One pixel, by where it is in the frame: its column from the left, its "
       "row from the top."},
      {"Lists",
       "Several values under one name, one after the other. Keep a list first: "
       "what can be done with it is then here."},
      {"Functions", "Steps you give a name, to use them in several places."},
      {"Control", "When something is done, and how many times."},
      {"Math", "Drop these on a white place in another block."},
      {"Output", "To see a value while the pipeline plays."},
      {"C++", "For what the blocks cannot say."},
      {"Notes", "For who reads this later."},
  };
  const auto it = kAbout.find(family);
  return it == kAbout.end() ? "" : it->second;
}

// ---- the tree as blocks

class Writer {
 public:
  explicit Writer(const Spec& spec) : kind_(Resolved(spec)) {
    for (const Property& p : spec.properties) {
      std::string name = p.name;
      std::replace(name.begin(), name.end(), '-', '_');
      properties_.insert(name);
    }
    const std::vector<ScriptWord> words = WordsOf(spec);
    if (!words.empty()) event_ = words[0].words;
    for (const ScriptWord& w : words) {
      if (w.shape == "hat") continue;
      if (w.family == "Frame" || w.family == "Audio" || w.family == "Buffer") {
        given_family_ = w.family;  // the family of what the hook is given
        break;
      }
    }
  }

  json::Writer w;

  // The script's own functions.
  void Own(const Tree& tree) {
    for (const Top& t : tree.tops) {
      if (t.kind == Top::Kind::kKept) {
        own_[t.name] =
            t.value->kind == Expr::Kind::kList ? "Lists" : "Variables";
      }
      Named(t.body);
      if (t.kind != Top::Kind::kFunction) continue;
      functions_.insert(t.name);
      for (const std::string& p : t.params) {
        roles_[t.name][p] = script::RoleOf(tree, t, p, kind_);
      }
    }
  }

  // What is in scope in a hook: what it is given, and a loop's item.
  void Scope(const Top& t) {
    names_.clear();
    given_.clear();
    item_.clear();
    object_.clear();
    int items = 0, objects = 0;
    for (const std::string& p : t.params) {
      const Role role =
          t.kind == Top::Kind::kHook ? Role::kGiven : roles_[t.name][p];
      if (role == Role::kList) names_[p] = "Lists";
      if (role == Role::kValue || role == Role::kList) continue;
      const bool object = role == Role::kObject;
      names_[p] = object ? "Objects" : given_family_;
      (object ? object_ : role == Role::kItem ? item_ : given_) = p;
      items += role == Role::kItem ? 1 : 0;
      objects += object ? 1 : 0;
    }
    // One frame, one pixel, one object at a time: no name has to say which.
    plain_ = !Nested(t.body, items > 0, objects > 0) && items + objects <= 1 &&
             (items == 0 || t.params[0] == item_) &&
             (objects == 0 || t.params[0] == object_);
  }
  void Name(const std::string& name, const std::string& family) {
    names_[name] = family;
    if (family == "Frame" || family == "Audio") item_ = name;
    if (family == "Objects") object_ = name;
  }

  void TopBlock(const Top& t) {
    Scope(t);
    w.BeginObject();
    switch (t.kind) {
      case Top::Kind::kHook: {
        const std::string words =
            event_.empty() ? "when " + t.name + " comes" : event_;
        Common("hook", "Events", "hat", words, t.line);
        w.Key("phrase").String(plain_ ? words : words + ", call it {param}");
        w.Key("name").String(t.name);
        w.Key("param").String(t.params.empty() ? "" : t.params[0]);
        break;
      }
      case Top::Kind::kKept:
        Common("keep",
               t.value->kind == Expr::Kind::kList ? "Lists" : "Variables",
               "top", "keep", t.line);
        w.Key("phrase").String(
            t.value->kind != Expr::Kind::kList ? "keep {name}, at first {value}"
            : t.value->args.empty() ? "keep a list {name}, at first empty"
                                    : "keep a list {name}, at first {value}");
        w.Key("name").String(t.name);
        w.Key("value");
        Value(*t.value);
        break;
      case Top::Kind::kFunction: {
        Common("function", "Functions", "top", "function", t.line);
        const bool object = !object_.empty();
        const bool item = plain_ && (object || !item_.empty());
        w.Key("phrase").String(
            item ? "define {name} for " +
                       std::string(object ? "an object"
                                   : kind_ == Archetype::kAudioFilter
                                       ? "a sample"
                                       : "a pixel") +
                       ", with {params}"
                 : "define {name} with {params}");
        w.Key("name").String(t.name);
        if (item) {
          w.Key("item").String(object ? object_ : item_);
          w.Key("item_of").String(object ? "objects"
                                  : kind_ == Archetype::kAudioFilter
                                      ? "samples"
                                      : "pixels");
        }
        std::string params;
        for (size_t i = item ? 1 : 0; i < t.params.size(); ++i) {
          params += (params.empty() ? "" : ", ") + t.params[i];
        }
        w.Key("params").String(params);
        break;
      }
    }
    Strings("notes", t.notes);
    if (!t.note.empty()) w.Key("note").String(t.note);
    if (t.kind != Top::Kind::kKept) {
      w.Key("body");
      Body(t.body);
    }
    w.End();
  }

  void Strings(const char* key, const std::vector<std::string>& all) {
    w.Key(key).BeginArray();
    for (const std::string& s : all) w.String(s);
    w.End();
  }

  void Body(const std::vector<Stmt>& body) {
    w.BeginArray();
    for (const Stmt& s : body) Statement(s);
    w.End();
  }

  void Statement(const Stmt& s) {
    w.BeginObject();
    switch (s.kind) {
      case Stmt::Kind::kAssign: {
        static const std::map<std::string, std::string> kWords{
            {"=", "set"},
            {"+=", "change by"},
            {"-=", "decrease by"},
            {"*=", "multiply by"},
            {"/=", "divide by"}};
        Common("set", FamilyOf(*s.target, "Variables"), "stack",
               kWords.at(s.op), s.line);
        w.Key("phrase").String(s.op == "="
                                   ? "set {target} to {value}"
                                   : (s.op == "+="   ? "increase"
                                      : s.op == "-=" ? "decrease"
                                      : s.op == "*=" ? "multiply"
                                                     : "divide") +
                                         std::string(" {target} by {value}"));
        w.Key("op").String(s.op);
        w.Key("target");
        Value(*s.target);
        w.Key("value");
        Value(*s.value);
        break;
      }
      case Stmt::Kind::kExpr: {
        std::string name;
        if (s.value->kind == Expr::Kind::kCall &&
            s.value->args[0]->kind == Expr::Kind::kName) {
          name = s.value->args[0]->text;
        }
        const bool out = name == "print" || name == "log";
        const bool own = functions_.count(name) > 0;
        if (const std::string of_list = ListPhrase(*s.value);
            !of_list.empty()) {
          Common("do", "Lists", "stack", s.value->args[0]->text, s.line);
          w.Key("phrase").String(of_list);
          w.Key("value");
          Value(*s.value);
          break;
        }
        Common("do",
               out   ? "Output"
               : own ? "Functions"
                     : "Control",
               "stack", out || own ? name : "do", s.line);
        w.Key("phrase").String(DoPhrase(*s.value, name, own));
        w.Key("value");
        Value(*s.value);
        break;
      }
      case Stmt::Kind::kIf: {
        Common("if", "Control", "c",
               s.blocks.size() > s.conditions.size() ? "if else" : "if",
               s.line);
        w.Key("phrases").BeginArray();  // one over each body
        for (size_t i = 0; i < s.blocks.size(); ++i) {
          w.String(i >= s.conditions.size()
                       ? "otherwise"
                       : (i == 0 ? "if {conditions/" : "or if {conditions/") +
                             std::to_string(i) + "}");
        }
        w.End();
        w.Key("conditions").BeginArray();
        for (const auto& c : s.conditions) Value(*c);
        w.End();
        w.Key("bodies").BeginArray();
        for (const auto& b : s.blocks) Body(b);
        w.End();
        break;
      }
      case Stmt::Kind::kFor: {
        const std::string walked = Walked(s);
        const std::string family = !walked.empty()    ? FamilyOfWalk(walked)
                                   : OfList(*s.value) ? "Lists"
                                                      : "Control";
        Common("for", family, "c", "for each", s.line);
        w.Key("phrase").String(ForPhrase(s));
        w.Key("variable").String(s.op);
        w.Key("in");
        Value(*s.value);
        const std::string outer = names_.count(s.op) ? names_[s.op] : "";
        const std::string outer_item = item_, outer_object = object_;
        Name(s.op, walked.empty() ? "Variables" : family);
        w.Key("body");
        Body(s.blocks[0]);
        item_ = outer_item;
        object_ = outer_object;
        if (outer.empty()) {
          names_.erase(s.op);
        } else {
          names_[s.op] = outer;
        }
        break;
      }
      case Stmt::Kind::kWhile:
        Common("while", "Control", "c", "repeat while", s.line);
        w.Key("phrase").String("repeat as long as {condition}");
        w.Key("condition");
        Value(*s.value);
        w.Key("body");
        Body(s.blocks[0]);
        break;
      case Stmt::Kind::kCpp:
        Common("cpp", "C++", "stack", "C++", s.line);
        Strings("lines", s.lines);
        break;
      case Stmt::Kind::kNote:
        Common("note", "Notes", "stack", "note", s.line);
        w.Key("text").String(s.op);
        break;
      case Stmt::Kind::kPass:
        Common("pass", "Control", "stack", "do nothing", s.line);
        break;
      case Stmt::Kind::kDrop:
        Common("drop", "Buffer", "cap", "throw the buffer away", s.line);
        break;
      case Stmt::Kind::kStop:
        Common("stop", "Buffer", "cap", "end the stream", s.line);
        break;
      case Stmt::Kind::kBreak:
        Common("break", "Control", "cap", "stop repeating", s.line);
        break;
      case Stmt::Kind::kContinue:
        Common("continue", "Control", "cap", "skip to the next turn", s.line);
        break;
      case Stmt::Kind::kReturn:
        if (s.value == nullptr) {
          Common("return", "Control", "cap", "stop here", s.line);
          break;
        }
        Common("return", "Functions", "cap", "answer with", s.line);
        w.Key("phrase").String("answer with {value}");
        w.Key("value");
        Value(*s.value);
        break;
    }
    if (!s.note.empty()) w.Key("note").String(s.note);
    w.End();
  }

  void Value(const Expr& e) {
    w.BeginObject();
    const char* shape = Boolean(e) ? "boolean" : "reporter";
    switch (e.kind) {
      case Expr::Kind::kNumber:
        Common("number", "Math", shape, e.text, e.line);
        w.Key("value").String(e.text);
        break;
      case Expr::Kind::kString:
        Common("text", "Math", shape, e.text, e.line);
        w.Key("value").String(e.text);
        break;
      case Expr::Kind::kBool:
        Common("bool", "Math", shape, e.text, e.line);
        w.Key("value").String(e.text);
        break;
      case Expr::Kind::kName:
        Common("name", FamilyOf(e, "Variables"), shape, e.text, e.line);
        if (const char* known = Known(e.text)) {
          w.Key("phrase").String(std::string("the ") + known);
        }
        w.Key("name").String(e.text);
        break;
      case Expr::Kind::kMember:
        Common("member", FamilyOf(e, "Variables"), shape, e.text, e.line);
        w.Key("phrase").String(MemberPhrase(e));
        w.Key("of");
        Value(*e.args[0]);
        w.Key("member").String(e.text);
        break;
      case Expr::Kind::kCall: {
        const Expr& callee = *e.args[0];
        std::string family = FamilyOf(callee, "Math");
        if (callee.kind == Expr::Kind::kName &&
            (callee.text == "print" || callee.text == "log")) {
          family = "Output";
        }
        // Asked of a list: how many it holds, its sum, one taken out.
        if ((callee.kind == Expr::Kind::kName && e.args.size() == 2 &&
             !functions_.count(callee.text) && OfList(*e.args[1])) ||
            (callee.kind == Expr::Kind::kMember && OfList(*callee.args[0]))) {
          family = family == "Output" ? family : "Lists";
        }
        Common("call", family, shape, callee.text, e.line);
        w.Key("phrase").String(callee.kind == Expr::Kind::kName &&
                                       functions_.count(callee.text)
                                   ? OwnPhrase(e, "args/")
                                   : CallPhrase(e));
        w.Key("callee");
        Value(callee);
        w.Key("args").BeginArray();
        for (size_t i = 1; i < e.args.size(); ++i) Value(*e.args[i]);
        w.End();
        break;
      }
      case Expr::Kind::kIndex:
        Common("place", "Lists", shape, "value", e.line);
        w.Key("phrase").String(PlacePhrase(e.args[1].get(), "{at}", "{of}"));
        w.Key("of");
        Value(*e.args[0]);
        w.Key("at");
        Value(*e.args[1]);
        break;
      case Expr::Kind::kList: {
        Common("list", "Lists", shape, "list", e.line);
        std::string phrase = e.args.empty() ? "an empty list" : "the list";
        for (size_t i = 0; i < e.args.size(); ++i) {
          phrase +=
              (i == 0 ? " {items/" : " , {items/") + std::to_string(i) + "}";
        }
        w.Key("phrase").String(phrase);
        w.Key("items").BeginArray();
        for (const auto& a : e.args) Value(*a);
        w.End();
        break;
      }
      case Expr::Kind::kUnary:
      case Expr::Kind::kBinary:
        Common("op", e.text.ends_with("in") ? "Lists" : "Math", shape, e.text,
               e.line);
        w.Key("phrase").String(OpPhrase(e));
        w.Key("op").String(e.text);
        w.Key("args").BeginArray();
        for (const auto& a : e.args) Value(*a);
        w.End();
        break;
    }
    w.Key("script").String(script::PrintValue(e));
    w.End();
  }

 private:
  // The names these steps give values, and which of them are lists.
  void Named(const std::vector<Stmt>& body) {
    for (const Stmt& s : body) {
      if (s.kind == Stmt::Kind::kAssign &&
          s.target->kind == Expr::Kind::kName) {
        if (s.value->kind == Expr::Kind::kList) {
          own_[s.target->text] = "Lists";
        } else {
          own_.emplace(s.target->text, "Variables");
        }
      }
      for (const auto& b : s.blocks) Named(b);
    }
  }

  // A list, by its name or written out.
  bool OfList(const Expr& e) const {
    return e.kind == Expr::Kind::kList ||
           (e.kind == Expr::Kind::kName && FamilyOf(e, "") == "Lists");
  }

  // What a step does to a list; "" when it is not one of a list's.
  std::string ListPhrase(const Expr& call) const {
    if (call.kind != Expr::Kind::kCall ||
        call.args[0]->kind != Expr::Kind::kMember ||
        !OfList(*call.args[0]->args[0])) {
      return "";
    }
    const std::string& name = call.args[0]->text;
    const std::string list = "{value/callee/of}";
    if (name == "append" && call.args.size() == 2) {
      return "add {value/args/0} to " + list;
    }
    if (name == "clear" && call.args.size() == 1) return "empty " + list;
    if (name != "pop" || call.args.size() > 2) return "";
    const Expr* place = call.args.size() == 1 ? nullptr : call.args[1].get();
    return place != nullptr && place->text == "0"
               ? "take the first out of " + list
               : "take " + PlacePhrase(place, "{value/args/0}", list) + " out";
  }

  // The word for what a name can only be here: "pixel"; nullptr: say the name.
  const char* Known(const std::string& name) const {
    if (!plain_ || name.empty()) return nullptr;
    const bool audio = kind_ == Archetype::kAudioFilter;
    if (name == item_) return audio ? "sample" : "pixel";
    if (name == object_) return "object";
    if (name != given_) return nullptr;
    return kind_ == Archetype::kVideoFilter ? "frame"
           : audio                          ? "sound"
                                            : "buffer";
  }

  std::string MemberPhrase(const Expr& e) const {
    static const std::map<std::string, std::string> kWords{
        {"r", "red"},
        {"g", "green"},
        {"b", "blue"},
        {"a", "opacity"},
        {"x", "column"},
        {"y", "row"},
        {"width", "frame width"},
        {"height", "frame height"},
        {"format", "frame format"},
        {"value", "sample"},
        {"channel", "channel"},
        {"index", "number"},
        {"channels", "number of channels"},
        {"rate", "samples a second"},
        {"count", "samples in this piece"},
        {"size", "buffer size"},
        {"pts", "buffer time"},
        {"duration", "buffer length"},
        {"found", "number of objects found"},
    };
    static const std::map<std::string, std::string> kOfObject{
        {"label", "object label"},        {"confidence", "object confidence"},
        {"id", "object tracking number"}, {"source", "object camera"},
        {"left", "object left edge"},     {"top", "object top edge"},
        {"width", "object width"},        {"height", "object height"},
    };
    const Expr& of = *e.args[0];
    if (script::IsPlace(of) && of.args.size() == 3) {
      const auto it = kWords.find(e.text);
      return (it == kWords.end() ? e.text : it->second) +
             " at column {of/args/0}, row {of/args/1}" +
             (of.args[0]->text == "original" ? ", as it came" : "");
    }
    const auto& words = FamilyOf(of, "") == "Objects" ? kOfObject : kWords;
    const auto it = words.find(e.text);
    const std::string word = it == words.end() ? e.text : it->second;
    return of.kind == Expr::Kind::kName && Known(of.text) != nullptr
               ? word
               : word + " of {of}";
  }

  // A for's: what it walks, in words.
  std::string ForPhrase(const Stmt& s) const {
    const Expr& in = *s.value;
    if (const std::string walked = Walked(s); !walked.empty()) {
      if (walked == "objects") {
        return plain_ ? "for each object found"
                      : "for each object {variable} found in {in/callee/of}";
      }
      const std::string each =
          walked == "pixels" ? "for each pixel" : "for each sample";
      if (!plain_) return each + " {variable} of {in/callee/of}";
      const Expr& of = *in.args[0]->args[0];
      return FamilyOf(of, "") == "Objects" ? each + " of the object" : each;
    }
    if (in.kind == Expr::Kind::kCall && in.args[0]->text == "range") {
      const std::string counted =
          script::Uses(s.blocks[0], s.op) ? ", counting in {variable}" : "";
      if (in.args.size() == 2) {
        return "repeat {in/args/0} times" + counted;
      }
      std::string text =
          "count {variable} from {in/args/0} to just before {in/args/1}";
      if (in.args.size() == 4) text += ", in steps of {in/args/2}";
      return text;
    }
    return "for each {variable} in {in}";
  }

  // A call of the script's own function: its name, then what it is given.
  std::string OwnPhrase(const Expr& call, const std::string& at) const {
    std::string out = call.args[0]->text;
    for (size_t i = 1; i < call.args.size(); ++i) {
      const Expr& arg = *call.args[i];
      const char* known =
          arg.kind == Expr::Kind::kName ? Known(arg.text) : nullptr;
      out += i == 1 ? " with " : ", ";
      out += known != nullptr ? std::string("the ") + known
                              : "{" + at + std::to_string(i - 1) + "}";
    }
    return out;
  }

  std::string DoPhrase(const Expr& call, const std::string& name,
                       bool own) const {
    if (own) return "do " + OwnPhrase(call, "value/args/");
    if (name != "print" && name != "log") return "{value}";
    std::string out =
        name == "print" ? "write to the terminal" : "write to the log";
    for (size_t i = 1; i < call.args.size(); ++i) {
      out += " {value/args/" + std::to_string(i - 1) + "}";
    }
    return out;
  }

  void Common(const char* block, const std::string& family, const char* shape,
              const std::string& words, int line) {
    w.Key("block").String(block);
    w.Key("family").String(family);
    w.Key("shape").String(shape);
    w.Key("words").String(words);
    w.Key("line").Integer(line);
  }

  // A name's family: what it stands for; a member's is its object's.
  std::string FamilyOf(const Expr& e, const std::string& otherwise) const {
    if (script::IsPlace(e)) return "Places";
    if (e.kind == Expr::Kind::kIndex) return "Lists";
    if (e.kind == Expr::Kind::kMember) return FamilyOf(*e.args[0], otherwise);
    if (e.kind != Expr::Kind::kName) return otherwise;
    if (properties_.count(e.text)) return "Properties";
    auto it = names_.find(e.text);
    if (it != names_.end() && !it->second.empty()) return it->second;
    if (functions_.count(e.text)) return "Functions";
    if (auto own = own_.find(e.text); own != own_.end()) return own->second;
    if (script::IsFunction(e.text)) return "Math";
    return otherwise;
  }

  std::set<std::string> properties_, functions_;
  std::map<std::string, std::string> own_;  // the script's names: the family
  // A function's: what each thing it is given is.
  std::map<std::string, std::map<std::string, Role>> roles_;
  Archetype kind_;
  // The names of what is given, of the pixel or sample, and of the object.
  std::string given_, item_, object_;
  bool plain_ = true;  // those need no name
  std::string given_family_ = "Buffer";
  std::string event_;                         // the hook's words
  std::map<std::string, std::string> names_;  // in scope: the family of each
};

// ---- blocks read back into a tree

bool IsName(const std::string& text) {
  if (text.empty() || (text[0] >= '0' && text[0] <= '9')) return false;
  for (char c : text) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_';
    if (!ok) return false;
  }
  return true;
}

bool IsNumber(const std::string& text) {
  if (text.empty()) return false;
  for (char c : text) {
    const bool ok = (c >= '0' && c <= '9') || c == '.' || c == 'e' ||
                    c == 'E' || c == '+' || c == '-';
    if (!ok) return false;
  }
  return text[0] != '+' && text[0] != '-';
}

bool OneLine(const std::string& text) {
  return text.find('\n') == std::string::npos &&
         text.find('\r') == std::string::npos;
}

class Reader {
 public:
  std::string why;

  std::optional<Tree> Run(const json::Value& all) {
    Tree tree;
    const json::Value* hooks = Member(all, "hooks", json::Value::Type::kArray);
    if (hooks == nullptr) return std::nullopt;
    for (const json::Value& h : hooks->items) {
      Top top;
      std::string block;
      if (!Text(h, "block", block) || !Name(h, "name", top.name) ||
          !Notes(h, "notes", top.notes) || !Note(h, top.note)) {
        return std::nullopt;
      }
      if (block == "keep") {
        top.kind = Top::Kind::kKept;
        top.value = Value(h, "value");
        if (top.value == nullptr) return std::nullopt;
      } else if (block == "hook") {
        top.params.emplace_back();
        if (!Name(h, "param", top.params[0])) return std::nullopt;
      } else if (block == "function") {
        top.kind = Top::Kind::kFunction;
        if (h.Find("item") != nullptr) {
          top.params.emplace_back();
          if (!Name(h, "item", top.params[0])) return std::nullopt;
        }
        if (!Names(h, "params", top.params)) return std::nullopt;
      } else {
        Fail("\"" + block + "\" is not a block that stands at the left edge");
        return std::nullopt;
      }
      if (block != "keep" && !Body(h, "body", top.body)) return std::nullopt;
      tree.tops.push_back(std::move(top));
    }
    if (all.Find("notes") != nullptr && !Notes(all, "notes", tree.tail)) {
      return std::nullopt;
    }
    return tree;
  }

 private:
  bool Fail(const std::string& message) {
    if (why.empty()) why = message;
    return false;
  }

  const json::Value* Member(const json::Value& v, const char* key,
                            json::Value::Type type) {
    const json::Value* m =
        v.type == json::Value::Type::kObject ? v.Find(key) : nullptr;
    if (m == nullptr || m->type != type) {
      Fail(std::string("a block has no ") + key + " where one is needed");
      return nullptr;
    }
    return m;
  }

  bool Text(const json::Value& v, const char* key, std::string& out) {
    const json::Value* m = Member(v, key, json::Value::Type::kString);
    if (m == nullptr) return false;
    out = m->text;
    return true;
  }

  bool Name(const json::Value& v, const char* key, std::string& out) {
    if (!Text(v, key, out)) return false;
    if (!IsName(out)) {
      return Fail("\"" + out + "\" is not a name: letters, digits and _");
    }
    return true;
  }

  // "x, y": names with commas between them.
  bool Names(const json::Value& v, const char* key,
             std::vector<std::string>& out) {
    std::string text;
    if (!Text(v, key, text)) return false;
    std::string name;
    for (const char c : text + ",") {
      if (c == ' ') continue;
      if (c != ',') {
        name += c;
        continue;
      }
      if (name.empty() && text.find_first_not_of(' ') == std::string::npos) {
        return true;  // it is given nothing
      }
      if (!IsName(name)) {
        return Fail("\"" + text + "\" is not a list of names: `x`, or `x, y`");
      }
      out.push_back(std::exchange(name, ""));
    }
    return true;
  }

  bool Note(const json::Value& v, std::string& out) {
    const json::Value* m = v.Find("note");
    if (m == nullptr) return true;
    if (m->type != json::Value::Type::kString || !OneLine(m->text)) {
      return Fail("a note is one line of text");
    }
    out = m->text;
    return true;
  }

  bool Notes(const json::Value& v, const char* key,
             std::vector<std::string>& out) {
    const json::Value* m = v.Find(key);
    if (m == nullptr) return true;
    if (m->type != json::Value::Type::kArray) {
      return Fail(std::string(key) + " is a list of texts");
    }
    for (const json::Value& n : m->items) {
      if (n.type != json::Value::Type::kString || !OneLine(n.text)) {
        return Fail("a note is one line of text");
      }
      out.push_back(n.text);
    }
    return true;
  }

  bool Body(const json::Value& v, const char* key, std::vector<Stmt>& out) {
    const json::Value* m = Member(v, key, json::Value::Type::kArray);
    return m != nullptr && Statements(*m, out);
  }

  bool Statements(const json::Value& list, std::vector<Stmt>& out) {
    if (list.type != json::Value::Type::kArray) {
      return Fail("a body is a list of blocks");
    }
    for (const json::Value& item : list.items) {
      Stmt s;
      if (!Statement(item, s)) return false;
      out.push_back(std::move(s));
    }
    return true;
  }

  bool Statement(const json::Value& v, Stmt& s) {
    std::string block;
    if (!Text(v, "block", block) || !Note(v, s.note)) return false;
    static const std::map<std::string, Stmt::Kind> kSimple{
        {"pass", Stmt::Kind::kPass},         {"drop", Stmt::Kind::kDrop},
        {"stop", Stmt::Kind::kStop},         {"break", Stmt::Kind::kBreak},
        {"continue", Stmt::Kind::kContinue}, {"return", Stmt::Kind::kReturn}};
    if (auto it = kSimple.find(block); it != kSimple.end()) {
      s.kind = it->second;
      if (block == "return" && v.Find("value") != nullptr) {
        s.value = Value(v, "value");
        return s.value != nullptr;
      }
      return true;
    }
    if (block == "set") {
      s.kind = Stmt::Kind::kAssign;
      if (!Text(v, "op", s.op)) return false;
      if (!OneOf(s.op, kAssignOps)) {
        return Fail("\"" + s.op + "\" is not a set block's way: = += -= *= /=");
      }
      s.target = Value(v, "target");
      if (s.target == nullptr) return false;
      if (s.target->kind != Expr::Kind::kName &&
          s.target->kind != Expr::Kind::kMember &&
          s.target->kind != Expr::Kind::kIndex) {
        return Fail(
            "a set block gives a value to a name, a member or a list's place");
      }
      s.value = Value(v, "value");
      return s.value != nullptr;
    }
    if (block == "do") {
      s.kind = Stmt::Kind::kExpr;
      s.value = Value(v, "value");
      return s.value != nullptr;
    }
    if (block == "if") {
      s.kind = Stmt::Kind::kIf;
      const json::Value* conditions =
          Member(v, "conditions", json::Value::Type::kArray);
      const json::Value* bodies =
          Member(v, "bodies", json::Value::Type::kArray);
      if (conditions == nullptr || bodies == nullptr) return false;
      if (conditions->items.empty() ||
          (bodies->items.size() != conditions->items.size() &&
           bodies->items.size() != conditions->items.size() + 1)) {
        return Fail(
            "an if block has a body for each condition, and one more for "
            "else");
      }
      for (const json::Value& c : conditions->items) {
        auto e = ValueOf(c);
        if (e == nullptr) return false;
        s.conditions.push_back(std::move(e));
      }
      for (const json::Value& b : bodies->items) {
        s.blocks.emplace_back();
        if (!Statements(b, s.blocks.back())) return false;
      }
      return true;
    }
    if (block == "for") {
      s.kind = Stmt::Kind::kFor;
      if (!Name(v, "variable", s.op)) return false;
      s.value = Value(v, "in");
      if (s.value == nullptr) return false;
      s.blocks.emplace_back();
      return Body(v, "body", s.blocks.back());
    }
    if (block == "while") {
      s.kind = Stmt::Kind::kWhile;
      s.value = Value(v, "condition");
      if (s.value == nullptr) return false;
      s.blocks.emplace_back();
      return Body(v, "body", s.blocks.back());
    }
    if (block == "cpp") {
      s.kind = Stmt::Kind::kCpp;
      const json::Value* lines = Member(v, "lines", json::Value::Type::kArray);
      if (lines == nullptr) return false;
      for (const json::Value& l : lines->items) {
        if (l.type != json::Value::Type::kString || !OneLine(l.text)) {
          return Fail("a C++ block's lines are texts of one line each");
        }
        s.lines.push_back(l.text);
      }
      if (std::all_of(s.lines.begin(), s.lines.end(), [](const std::string& l) {
            return l.find_first_not_of(' ') == std::string::npos;
          })) {
        return Fail("a C++ block holds at least one line of C++");
      }
      return true;
    }
    if (block == "note") {
      s.kind = Stmt::Kind::kNote;
      if (!Text(v, "text", s.op)) return false;
      if (!OneLine(s.op)) return Fail("a note is one line of text");
      return true;
    }
    return Fail("\"" + block + "\" is not a block that stands in a body");
  }

  std::unique_ptr<Expr> Value(const json::Value& v, const char* key) {
    const json::Value* m = Member(v, key, json::Value::Type::kObject);
    return m == nullptr ? nullptr : ValueOf(*m);
  }

  std::unique_ptr<Expr> Make(Expr::Kind kind, std::string text) {
    auto e = std::make_unique<Expr>();
    e->kind = kind;
    e->text = std::move(text);
    return e;
  }

  std::unique_ptr<Expr> ValueOf(const json::Value& v) {
    std::string block, text;
    if (!Text(v, "block", block)) return nullptr;
    if (block == "number") {
      if (!Text(v, "value", text)) return nullptr;
      if (!IsNumber(text)) {
        Fail("\"" + text + "\" is not a number");
        return nullptr;
      }
      return Make(Expr::Kind::kNumber, text);
    }
    if (block == "text") {
      if (!Text(v, "value", text)) return nullptr;
      return Make(Expr::Kind::kString, text);
    }
    if (block == "bool") {
      if (!Text(v, "value", text)) return nullptr;
      if (text != "True" && text != "False") {
        Fail("a true or false block holds True or False");
        return nullptr;
      }
      return Make(Expr::Kind::kBool, text);
    }
    if (block == "name") {
      if (!Name(v, "name", text)) return nullptr;
      return Make(Expr::Kind::kName, text);
    }
    if (block == "member") {
      if (!Name(v, "member", text)) return nullptr;
      auto of = Value(v, "of");
      if (of == nullptr) return nullptr;
      auto e = Make(Expr::Kind::kMember, text);
      e->args.push_back(std::move(of));
      return e;
    }
    if (block == "place") {
      auto of = Value(v, "of");
      auto at = Value(v, "at");
      if (of == nullptr || at == nullptr) return nullptr;
      auto e = Make(Expr::Kind::kIndex, "");
      e->args.push_back(std::move(of));
      e->args.push_back(std::move(at));
      return e;
    }
    if (block == "list") {
      const json::Value* items = Member(v, "items", json::Value::Type::kArray);
      if (items == nullptr) return nullptr;
      auto e = Make(Expr::Kind::kList, "");
      for (const json::Value& i : items->items) {
        auto item = ValueOf(i);
        if (item == nullptr) return nullptr;
        e->args.push_back(std::move(item));
      }
      return e;
    }
    if (block == "call") {
      auto callee = Value(v, "callee");
      const json::Value* args = Member(v, "args", json::Value::Type::kArray);
      if (callee == nullptr || args == nullptr) return nullptr;
      auto e = Make(Expr::Kind::kCall, "");
      e->args.push_back(std::move(callee));
      for (const json::Value& a : args->items) {
        auto arg = ValueOf(a);
        if (arg == nullptr) return nullptr;
        e->args.push_back(std::move(arg));
      }
      return e;
    }
    if (block == "op") {
      const json::Value* args = Member(v, "args", json::Value::Type::kArray);
      if (!Text(v, "op", text) || args == nullptr) return nullptr;
      const bool unary =
          args->items.size() == 1 && (text == "-" || text == "not");
      const bool binary = args->items.size() == 2 && OneOf(text, kBinaryOps);
      if (!unary && !binary) {
        Fail("\"" + text + "\" with " + std::to_string(args->items.size()) +
             " values is not an operation");
        return nullptr;
      }
      auto e = Make(unary ? Expr::Kind::kUnary : Expr::Kind::kBinary, text);
      for (const json::Value& a : args->items) {
        auto arg = ValueOf(a);
        if (arg == nullptr) return nullptr;
        e->args.push_back(std::move(arg));
      }
      return e;
    }
    Fail("\"" + block + "\" is not a block that holds a value");
    return nullptr;
  }
};

// The word that sets what this one reads ("p.r = 0" for "p.r"), or nullptr.
const ScriptWord* SetterOf(const ScriptWord& word,
                           const std::vector<ScriptWord>& words) {
  for (const ScriptWord& w : words) {
    if (w.script.starts_with(word.script + " = ")) return &w;
  }
  return nullptr;
}

// A body that is only `pass`: a palette block's empty slot.
void Empty(std::vector<Stmt>& body) {
  if (body.size() == 1 && body[0].kind == Stmt::Kind::kPass) body.clear();
}

std::string Indented(const std::string& text, const std::string& pad) {
  std::string out;
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    out += pad + text.substr(at, end - at) + "\n";
    at = end + 1;
  }
  return out;
}

// It stands under a loop over the frame's or the samples' own parts.
bool LoopOver(const ScriptWord& word) {
  return !word.inside.empty() &&
         (word.family == "Frame" || word.family == "Audio" ||
          word.family == "Objects" ||
          (word.family == "Functions" && word.inside.starts_with("for ")));
}

// A palette entry's "set" (the step that sets a value) and "wrapped" (the
// step in its loop).
void Step(Writer& writer, const ScriptWord& step, const std::string& hook,
          bool set) {
  std::vector<ScriptProblem> problems;
  const bool loops = !step.inside.empty();
  const Tree tree = script::ParseScript(
      hook + "\n    " + (loops ? step.inside + "\n        " : "") +
          step.script + "\n" +
          (step.script.ends_with(":") ? "            pass\n" : ""),
      problems);
  if (!problems.empty()) return;
  if (!loops) {  // it stands anywhere: what is kept
    writer.Scope(tree.tops[0]);
    writer.w.Key("set");
    writer.Statement(tree.tops[0].body.front());
    return;
  }
  const Stmt& loop = tree.tops[0].body.front();
  writer.Scope(tree.tops[0]);
  if (set) {
    writer.w.Key("set");
    writer.Name(loop.op, FamilyOfWalk(Walked(loop)));
    writer.Statement(loop.blocks[0].front());
  }
  writer.Scope(tree.tops[0]);
  writer.w.Key("wrapped");
  writer.Statement(loop);
}

}  // namespace

ScriptBlocks BlocksOf(const Spec& spec, std::string_view text) {
  ScriptBlocks out;
  const Tree tree = script::ParseScript(text, out.problems);
  if (!out.problems.empty()) return out;
  Writer writer(spec);
  writer.Own(tree);
  writer.w.BeginObject();
  writer.w.Key("hooks").BeginArray();
  for (const Top& t : tree.tops) writer.TopBlock(t);
  writer.w.End();
  writer.Strings("notes", tree.tail);
  writer.w.End();
  out.json = writer.w.str();
  return out;
}

BlocksScript ScriptOf(std::string_view json) {
  const auto value = json::Parse(std::string(json));
  if (!value) return {"", "the blocks are not JSON"};
  Reader reader;
  const std::optional<Tree> tree = reader.Run(*value);
  if (!tree) return {"", reader.why};
  std::string text = script::PrintScript(*tree);
  std::vector<ScriptProblem> problems;
  (void)script::ParseScript(text, problems);
  if (!problems.empty()) {
    return {"", "line " + std::to_string(problems[0].line) + ": " +
                    problems[0].message};
  }
  return {std::move(text), ""};
}

std::string PaletteOf(const Spec& spec, std::string_view script) {
  const std::vector<ScriptWord> words = WordsOf(spec, script);
  Writer writer(spec);
  std::vector<ScriptProblem> unread;
  writer.Own(script::ParseScript(script, unread));
  writer.w.BeginArray();
  if (words.empty()) {
    writer.w.End();
    return writer.w.str();
  }
  const std::string hook = words[0].script;
  for (const ScriptWord& word : words) {
    // The word placed in a hook, so that it is read with what it stands in.
    const bool top = word.shape == "top" || word.shape == "hat";
    const bool in_function = word.inside.starts_with("def ");
    std::string text = top ? "" : (in_function ? word.inside : hook) + "\n";
    std::string pad = top ? "" : "    ";
    if (!word.inside.empty() && !in_function) {
      text += pad + word.inside + "\n";
      pad += "    ";
    }
    const bool value = word.shape == "reporter" || word.shape == "boolean";
    std::string body = value ? "gps_value = " + word.script : word.script;
    if (body.back() == ':') body += "\n    pass";
    text += Indented(body, pad);
    if (word.family == "Notes") text += pad + "pass\n";
    std::vector<ScriptProblem> problems;
    Tree tree = script::ParseScript(text, problems);
    if (!problems.empty() || tree.tops.empty()) continue;
    std::vector<Stmt>* body_of = &tree.tops[0].body;
    if (!word.inside.empty() && !body_of->empty() &&
        !body_of->front().blocks.empty()) {
      body_of = &body_of->front().blocks[0];
    }
    writer.w.BeginObject();
    writer.w.Key("family").String(word.family);
    writer.w.Key("about").String(AboutOf(word.family));
    writer.w.Key("shape").String(word.shape);
    writer.w.Key("words").String(word.words);
    writer.w.Key("script").String(word.script);
    writer.w.Key("inside").String(word.inside);
    writer.w.Key("block");
    if (top) {
      tree.tops[0].body.clear();
      writer.TopBlock(tree.tops[0]);
    } else if (!body_of->empty()) {
      writer.Scope(tree.tops[0]);
      if (!word.inside.empty() && !in_function) {
        const Stmt& loop = tree.tops[0].body.front();
        const std::string walked = Walked(loop);
        writer.Name(loop.op,
                    walked.empty() ? "Variables" : FamilyOfWalk(walked));
      }
      Stmt& s = body_of->front();
      for (auto& b : s.blocks) Empty(b);
      if (value) {
        writer.Value(*s.value);
      } else {
        writer.Statement(s);
      }
    } else {
      writer.w.Null();
    }
    // Where it is put as a step: itself, or what sets it; and that in the
    // loop it needs (PutWord).
    const ScriptWord* step = value ? SetterOf(word, words) : &word;
    if (step != nullptr && (value || LoopOver(*step))) {
      Step(writer, *step, hook, value);
    }
    writer.w.End();
  }
  writer.w.End();
  return writer.w.str();
}

}  // namespace gps::forge
