// words.cc – what a kind's hook can be written with: the palette's words
// (script.h's WordsOf).
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/kinds.h"
#include "forge/script/script.h"
#include "forge/script/tree.h"
#include "forge/spec/spec.h"

namespace gps::forge {
namespace {

std::string ChannelName(const std::string& channel) {
  if (channel == "r") return "red";
  if (channel == "g") return "green";
  if (channel == "b") return "blue";
  return channel == "a" ? "opacity" : channel;
}

// The names a body gives a value, and those that count its turns.
void NamedIn(const std::vector<script::Stmt>& body,
             std::map<std::string, bool>& out) {
  for (const script::Stmt& s : body) {
    if (s.kind == script::Stmt::Kind::kAssign && s.op == "=" &&
        s.target->kind == script::Expr::Kind::kName) {
      const script::Expr::Kind kind = s.value->kind;
      if (kind == script::Expr::Kind::kList) continue;  // ListsIn's
      out[s.target->text] = kind != script::Expr::Kind::kString &&
                            kind != script::Expr::Kind::kBool;
    }
    if (s.kind == script::Stmt::Kind::kFor &&
        s.value->kind == script::Expr::Kind::kCall &&
        s.value->args[0]->text == "range") {
      out[s.op] = false;  // it counts by itself
    }
    if (s.kind == script::Stmt::Kind::kFor &&
        (s.value->kind == script::Expr::Kind::kName ||
         s.value->kind == script::Expr::Kind::kList)) {
      out[s.op] = false;  // a list's values, one after the other
    }
    for (const auto& b : s.blocks) NamedIn(b, out);
  }
}

// A value of the kind a list holds, by what is put in it: "", False or 0.
std::string Sample(const script::Expr& e) {
  using Kind = script::Expr::Kind;
  if (e.kind == Kind::kString) return "\"\"";
  if (e.kind == Kind::kMember && (e.text == "label" || e.text == "format")) {
    return "\"\"";
  }
  return e.kind == Kind::kBool ? "False" : "0";
}
// Every list of the script, with a value it could hold.
class Lists {
 public:
  explicit Lists(const script::Tree& tree) {
    for (const script::Top& t : tree.tops) {
      if (t.kind == script::Top::Kind::kKept) Named(t.name, *t.value);
      In(t.body);
    }
  }
  const std::map<std::string, std::string>& all() const { return all_; }

 private:
  void Named(const std::string& name, const script::Expr& value) {
    if (value.kind != script::Expr::Kind::kList) return;
    all_.try_emplace(name, "0");
    if (!value.args.empty()) all_[name] = Sample(*value.args[0]);
  }
  void In(const std::vector<script::Stmt>& body) {
    using Kind = script::Expr::Kind;
    for (const script::Stmt& s : body) {
      if (s.kind == script::Stmt::Kind::kAssign &&
          s.target->kind == Kind::kName) {
        Named(s.target->text, *s.value);
      }
      if (s.value != nullptr && s.value->kind == Kind::kCall &&
          s.value->args.size() == 2 &&
          s.value->args[0]->kind == Kind::kMember &&
          s.value->args[0]->text == "append") {
        const auto it = all_.find(s.value->args[0]->args[0]->text);
        if (it != all_.end() && it->second == "0") {
          it->second = Sample(*s.value->args[1]);
        }
      }
      for (const auto& b : s.blocks) In(b);
    }
  }

  std::map<std::string, std::string> all_;
};

bool GivesBack(const std::vector<script::Stmt>& body) {
  return std::any_of(body.begin(), body.end(), [](const script::Stmt& s) {
    return (s.kind == script::Stmt::Kind::kReturn && s.value != nullptr) ||
           std::any_of(s.blocks.begin(), s.blocks.end(), GivesBack);
  });
}

// A call of a script's function: with the loop's item where it uses a pixel
// or a sample, what the hook is given where it uses that, 0 elsewhere.
ScriptWord CallOf(const script::Tree& tree, const script::Top& f,
                  const script::HookShape& shape, Archetype kind,
                  const std::string& given) {
  ScriptWord w;
  w.family = "Functions";
  w.shape = GivesBack(f.body) ? "reporter" : "stack";
  w.words = "the steps of your " + f.name;
  std::string args;
  for (const std::string& p : f.params) {
    std::string arg = "0";
    switch (script::RoleOf(tree, f, p, kind)) {
      case script::Role::kValue:
        break;
      case script::Role::kGiven:
        arg = given;
        break;
      case script::Role::kItem:
        arg = shape.param == script::Type::kAudio ? "s" : "p";
        w.inside = "for " + arg + " in " + given +
                   (arg == "s" ? ".samples():" : ".pixels():");
        break;
      case script::Role::kObject:
        arg = "o";
        w.inside = "for o in " + given + ".objects():";
        break;
      case script::Role::kList: {
        const Lists lists(tree);
        arg = lists.all().empty() ? "my_list" : lists.all().begin()->first;
        break;
      }
    }
    args += (args.empty() ? "" : ", ") + arg;
  }
  w.script = f.name + "(" + args + ")";
  return w;
}

}  // namespace

std::vector<ScriptWord> WordsOf(const Spec& spec, std::string_view text) {
  using script::HookShape;
  using script::Type;
  const HookShape* shape = script::ShapeOf(Resolved(spec));
  if (shape == nullptr) return {};
  std::vector<ScriptProblem> unread;  // half a script has fewer words
  const script::Tree tree = script::ParseScript(text, unread);
  std::string p(1, shape->example[1]);  // "(f)": f
  for (const script::Top& t : tree.tops) {
    if (t.kind == script::Top::Kind::kHook && !t.params.empty()) {
      p = t.params[0];
    }
  }
  std::vector<ScriptWord> words{
      {"Events", "hat", shape->event,
       std::string("on ") + shape->hook + "(" + p + "):", ""}};
  auto add = [&](const char* family, const char* form, std::string what,
                 std::string text, std::string inside = "") {
    words.push_back(
        {family, form, std::move(what), std::move(text), std::move(inside)});
  };
  const char* const it = shape->param == Type::kFrame   ? "frame"
                         : shape->param == Type::kAudio ? "piece of sound"
                                                        : "buffer";
  if (shape->param == Type::kFrame) {
    const std::string loop = "for p in " + p + ".pixels():";
    add("Frame", "c", "goes through the frame dot by dot", loop);
    std::vector<std::string> formats;
    for (const Port& port : spec.ports) {
      if (port.direction == Direction::kSink) formats = FormatsOf(port);
    }
    std::vector<std::string> channels;
    for (const char* c : {"r", "g", "b", "a", "gray"}) {
      bool there = formats.empty();  // any format: every channel may be
      for (const std::string& f : formats) {
        for (const script::Layout& l : script::kLayouts) {
          there = there || (f == l.name && script::ChannelIn(l, c) >= 0);
        }
      }
      if (there) channels.emplace_back(c);
    }
    for (const std::string& c : channels) {
      add("Frame", "stack",
          "the pixel's " + ChannelName(c) + " becomes this: 0 none, 255 full",
          "p." + c + " = 0", loop);
    }
    for (const std::string& c : channels) {
      add("Frame", "stack",
          "the pixel gets this much more " + ChannelName(c) +
              "; with - in front, less",
          "p." + c + " += 20", loop);
    }
    for (const std::string& c : channels) {
      add("Frame", "reporter",
          "how much " + ChannelName(c) + " the pixel has, 0 to 255", "p." + c,
          loop);
    }
    add("Frame", "reporter", "where the pixel is: 0 at the left edge", "p.x",
        loop);
    add("Frame", "reporter", "where the pixel is: 0 at the top edge", "p.y",
        loop);
    add("Frame", "reporter", "how many pixels wide the frame is", p + ".width");
    add("Frame", "reporter", "how many pixels high the frame is",
        p + ".height");
    add("Frame", "reporter", "how its colours are stored, a text: \"RGBA\"",
        p + ".format");
    // One pixel by its place, wherever the steps are.
    std::erase(channels, "a");
    for (const std::string& c : channels) {
      add("Places", "stack",
          "one pixel's " + ChannelName(c) +
              " becomes this; column 0 is the left edge, row 0 the top",
          p + ".pixel(0, 0)." + c + " = 0");
    }
    for (const std::string& c : channels) {
      add("Places", "reporter",
          "how much " + ChannelName(c) + " the pixel at this place has now",
          p + ".pixel(0, 0)." + c);
    }
    for (const std::string& c : channels) {
      add("Places", "reporter",
          "the same, before your steps changed anything: for a mirror, a blur",
          p + ".original(0, 0)." + c);
    }
  } else if (shape->param == Type::kAudio) {
    const std::string loop = "for s in " + p + ".samples():";
    add("Audio", "c", "goes through the sound sample by sample", loop);
    add("Audio", "stack", "the sample becomes this: -1 to 1, 0 is silence",
        "s.value = 0", loop);
    add("Audio", "stack", "below 1 it is quieter, above 1 louder",
        "s.value *= 0.5", loop);
    add("Audio", "reporter", "the sample, from -1 to 1", "s.value", loop);
    add("Audio", "reporter", "the side it is for: in stereo 0 left, 1 right",
        "s.channel", loop);
    add("Audio", "reporter", "its place in this piece, from 0", "s.index",
        loop);
    add("Audio", "reporter", "how many channels: 2 for stereo",
        p + ".channels");
    add("Audio", "reporter", "how many samples make a second, such as 48000",
        p + ".rate");
    add("Audio", "reporter", "how many samples each channel has in this piece",
        p + ".count");
  } else {
    add("Buffer", "reporter", "how big it is, in bytes", p + ".size");
    add("Buffer", "reporter",
        "when it is shown, in nanoseconds from the start (-1: not said)",
        p + ".pts");
    add("Buffer", "reporter", "how long it lasts, in nanoseconds",
        p + ".duration");
    if (*shape->index != '\0') {
      add("Buffer", "reporter", "how many were made before this one",
          p + ".index");
    }
  }
  if (script::FindsObjects(*shape)) {
    const std::string loop = "for o in " + p + ".objects():";
    add("Objects", "c", "goes through what was found, one by one", loop);
    if (shape->param == Type::kFrame) {
      add("Objects", "c", "goes through the dots of the object only",
          "for p in o.pixels():", loop);
    }
    add("Objects", "c", "only for what the detector calls so",
        "if o.label == \"person\":", loop);
    add("Objects", "boolean", "is it this? As the detector calls it",
        "o.label == \"person\"", loop);
    add("Objects", "reporter", "what it is, as the detector calls it: a text",
        "o.label", loop);
    add("Objects", "reporter",
        "how sure the detector is, from 0 to 1 (-1: not said)", "o.confidence",
        loop);
    add("Objects", "reporter",
        "the same from frame to frame, after a tracker (-1: there is none)",
        "o.id", loop);
    add("Objects", "reporter", "where it begins, from the left", "o.left",
        loop);
    add("Objects", "reporter", "where it begins, from the top", "o.top", loop);
    add("Objects", "reporter", "how wide it is, in pixels", "o.width", loop);
    add("Objects", "reporter", "how high it is, in pixels", "o.height", loop);
    add("Objects", "reporter",
        "which camera it is from, when there are several: from 0", "o.source",
        loop);
    add("Objects", "reporter", std::string("how many were found in this ") + it,
        p + ".found");
  }
  if (*shape->no_drop == '\0') {
    add("Buffer", "cap", "it is thrown away: it does not go on", "drop");
  }
  if (Resolved(spec) == Archetype::kSource) {
    add("Buffer", "cap", "nothing comes after this", "stop");
  }
  for (const Property& prop : spec.properties) {
    std::string name = prop.name;
    std::replace(name.begin(), name.end(), '-', '_');
    add("Properties", "reporter",
        "what is set from outside as " + prop.name +
            (prop.blurb.empty() ? "" : " (" + prop.blurb + ")"),
        name);
  }
  add("Variables", "top",
      std::string("remembered from one ") + it +
          " to the next, as a counter is",
      "count = 0");
  for (const script::Top& t : tree.tops) {
    if (t.kind != script::Top::Kind::kKept ||
        t.value->kind == script::Expr::Kind::kList) {
      continue;
    }
    add("Variables", "reporter", "what you keep as " + t.name, t.name);
    const script::Expr::Kind kind = t.value->kind;
    if (kind != script::Expr::Kind::kString &&
        kind != script::Expr::Kind::kBool) {
      add("Variables", "stack", t.name + " grows by this", t.name + " += 1");
    }
    add("Variables", "stack", t.name + " becomes this",
        t.name + (kind == script::Expr::Kind::kString ? " = \"\""
                  : kind == script::Expr::Kind::kBool ? " = True"
                                                      : " = 0"));
  }
  add("Variables", "stack",
      std::string("a name for a value, forgotten after this ") + it,
      "number = 0");
  std::map<std::string, bool> named;  // and whether it is a number
  for (const script::Top& t : tree.tops) NamedIn(t.body, named);
  for (const auto& [name, number] : named) {
    if (std::any_of(tree.tops.begin(), tree.tops.end(),
                    [&name = name](const auto& t) { return t.name == name; })) {
      continue;  // what is kept: above
    }
    add("Variables", "reporter", "what you named " + name, name);
    if (number) {
      add("Variables", "stack", name + " grows by this", name + " += 1");
    }
  }
  add("Lists", "top",
      std::string("empty at first, and remembered from one ") + it +
          " to the next",
      "my_list = []");
  const Lists lists(tree);
  for (const auto& [list, value] : lists.all()) {
    add("Lists", "stack", "one more value, at its end",
        list + ".append(" + value + ")");
    add("Lists", "stack", "the oldest one goes: to keep only the last few",
        list + ".pop(0)");
    add("Lists", "stack", "it holds nothing any more", list + ".clear()");
    add("Lists", "c", "goes through its values, one by one",
        "for value in " + list + ":");
    add("Lists", "boolean", "is this value in it?", value + " in " + list);
    add("Lists", "boolean", "is it not in it yet?", value + " not in " + list);
    add("Lists", "reporter", "how many values it holds", "len(" + list + ")");
    add("Lists", "reporter", "one of its values: 0 is the first, -1 the last",
        list + "[0]");
    add("Lists", "stack", "the value at this place becomes another",
        list + "[0] = " + value);
    if (value != "0") continue;
    add("Lists", "reporter", "all its numbers added up", "sum(" + list + ")");
    add("Lists", "reporter", "", "min(" + list + ")");
    add("Lists", "reporter", "", "max(" + list + ")");
  }
  const std::string function = "def my_function():";
  add("Functions", "top", "steps of your own under one name", function);
  add("Functions", "cap", "the answer of your function, where it is used",
      "return 0", function);
  for (const script::Top& t : tree.tops) {
    if (t.kind != script::Top::Kind::kFunction) continue;
    ScriptWord w = CallOf(tree, t, *shape, Resolved(spec), p);
    add("Functions", w.shape.c_str(), w.words, w.script, w.inside);
  }
  add("Control", "c", "only when it is so", "if 0 > 0:\n    pass");
  add("Control", "c", "one or the other",
      "if 0 > 0:\n    pass\nelse:\n    pass");
  add("Control", "c", "the same steps, this many times", "for i in range(10):");
  add("Control", "c", "again and again, as long as it is so", "while 0 > 0:");
  add("Control", "cap", "out of the repeat, on with what is below it", "break",
      "for i in range(10):");
  add("Control", "cap", "leaves out the rest, on with the next turn",
      "continue", "for i in range(10):");
  add("Control", "cap", std::string("nothing more is done with this ") + it,
      "return");
  for (const char* op : {"+", "-", "*", "/"}) {
    add("Math", "reporter", "", std::string("0 ") + op + " 1");
  }
  for (const char* op : {"==", "!=", "<", ">", "<=", ">="}) {
    add("Math", "boolean", "", std::string("0 ") + op + " 0");
  }
  add("Math", "boolean", "both have to be so", "0 > 0 and 0 > 0");
  add("Math", "boolean", "one of them is enough", "0 > 0 or 0 > 0");
  add("Math", "boolean", "turns it around", "not 0 > 0");
  add("Math", "reporter", "never below the first, never above the second",
      "clamp(0, 0, 255)");
  add("Math", "reporter", "", "min(0, 1)");
  add("Math", "reporter", "", "max(0, 1)");
  add("Math", "reporter", "7 ÷ 2 leaves 1: to do something every 2nd time",
      "0 % 2");
  add("Math", "reporter", "how many times it fits: 7 ÷ 2 is 3", "0 // 2");
  add("Math", "reporter", "-5 becomes 5", "abs(0)");
  add("Math", "reporter", "2.6 becomes 3", "round(0)");
  add("Math", "reporter", "2.6 becomes 2", "int(0)");
  add("Math", "reporter", "2 becomes 2.0", "float(0)");
  add("Math", "reporter", "", "sqrt(0)");
  add("Math", "reporter", "a number", "0");
  add("Math", "reporter", "a text", "\"text\"");
  add("Math", "boolean", "it is so", "True");
  add("Math", "boolean", "it is not so", "False");
  add("Output", "stack",
      "a line in the terminal, or under Log while a pipeline runs here",
      "print(\"value\", 0)");
  add("Output", "stack", "a line in GStreamer's own log (GST_DEBUG=default:4)",
      "log(\"value\", 0)");
  add("C++", "stack", "it goes in as you write it", "cpp:\n    // C++ here");
  add("Notes", "stack", "for people: it does nothing", "# a note");
  return words;
}

}  // namespace gps::forge
