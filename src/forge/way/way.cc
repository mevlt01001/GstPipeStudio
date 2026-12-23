// way.cc – see way.h.
// SPDX-License-Identifier: MIT
#include "forge/way/way.h"

#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/script/script.h"
#include "forge/script/tree.h"
#include "forge/spec/spec.h"

namespace gps::forge {
namespace {

using script::Expr;
using script::Stmt;

// The script's line, without its indent, its comment and a last colon.
std::string LineOf(std::string_view text, int line) {
  size_t at = 0;
  for (int n = 1; n < line && at != std::string_view::npos; ++n) {
    at = text.find('\n', at);
    if (at != std::string_view::npos) ++at;
  }
  if (at == std::string_view::npos || at >= text.size()) return "";
  std::string out(text.substr(at, text.find('\n', at) - at));
  bool quoted = false;
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i] == '"' && (i == 0 || out[i - 1] != '\\')) quoted = !quoted;
    if (out[i] == '#' && !quoted) {
      out.resize(i);
      break;
    }
  }
  const size_t first = out.find_first_not_of(' ');
  if (first == std::string::npos) return "";
  out = out.substr(first, out.find_last_not_of(" \r") - first + 1);
  if (out.back() == ':') out.pop_back();
  return out;
}

std::string Without(const std::string& text, std::string_view head) {
  return text.starts_with(head) ? text.substr(head.size()) : text;
}

class Teller {
 public:
  Teller(std::string_view script, const script::Tree& tree, Archetype kind,
         std::vector<WayStep>& steps)
      : script_(script), tree_(tree), kind_(kind), steps_(steps) {
    for (const script::Top& t : tree.tops) {
      if (t.kind == script::Top::Kind::kFunction) functions_[t.name] = &t;
    }
  }

  void Body(const std::vector<Stmt>& body, int depth) {
    for (const Stmt& s : body) Statement(s, depth);
  }

 private:
  void Add(std::string title, std::string about, int line, int depth) {
    steps_.push_back({std::move(title), std::move(about), line, depth});
  }

  void Assign(const Stmt& s, int depth) {
    static const std::map<std::string, std::string> kChannels{
        {"r", "The pixel's red"},     {"g", "The pixel's green"},
        {"b", "The pixel's blue"},    {"a", "The pixel's opacity"},
        {"gray", "The pixel's gray"}, {"value", "The sample"}};
    const Expr& target = *s.target;
    std::string title = target.text + (s.op == "=" ? " is set" : " changes");
    if (target.kind == Expr::Kind::kIndex) {
      title = "A value of " + target.args[0]->text + " changes";
    }
    if (target.kind == Expr::Kind::kMember) {
      const auto it = kChannels.find(target.text);
      title = (it == kChannels.end() ? target.text : it->second) + " changes";
      if (script::IsPlace(*target.args[0])) {
        title = "One pixel: " + target.text + " changes";
        if (it != kChannels.end()) {
          title = "One" + it->second.substr(3) + " changes";
        }
      }
    }
    Add(title, LineOf(script_, s.line), s.line, depth);
  }

  // The name of what the hook is given: a frame, and not an object.
  bool Given(const Expr& e) const {
    return e.kind != Expr::Kind::kName || objects_.count(e.text) == 0;
  }

  void Loop(const Stmt& s, int depth) {
    std::string walked;
    if (s.kind == Stmt::Kind::kFor && s.value->kind == Expr::Kind::kCall &&
        s.value->args[0]->kind == Expr::Kind::kMember) {
      walked = s.value->args[0]->text;
    }
    if (walked == "objects") {
      Add("For each object found", "by a detector before this element", s.line,
          depth);
    } else if (walked == "pixels" && !Given(*s.value->args[0]->args[0])) {
      Add("For each pixel of the object", "those of its place only", s.line,
          depth);
    } else if (walked == "pixels") {
      Add("For each pixel", "width × height times", s.line, depth);
    } else if (walked == "samples") {
      Add("For each sample", "of every channel", s.line, depth);
    } else if (s.kind == Stmt::Kind::kFor &&
               s.value->kind == Expr::Kind::kName) {
      Add("For each value of " + s.value->text, "one after the other", s.line,
          depth);
    } else if (s.kind == Stmt::Kind::kFor) {
      Add("Again and again", LineOf(script_, s.line), s.line, depth);
    } else {
      Add("As long as " + Without(LineOf(script_, s.line), "while "), "",
          s.line, depth);
    }
    const bool object = walked == "objects" && objects_.insert(s.op).second;
    Body(s.blocks[0], depth + 1);
    if (object) objects_.erase(s.op);
  }

  void If(const Stmt& s, int depth) {
    for (size_t i = 0; i < s.blocks.size(); ++i) {
      if (i < s.conditions.size()) {
        const int line = i == 0 ? s.line : s.conditions[i]->line;
        const std::string text = LineOf(script_, line);
        Add("If " + Without(Without(text, "el"), "if "),
            i == 0 ? "" : "and none of those above", line, depth);
      } else {
        Add("Otherwise", "", s.line, depth);
      }
      Body(s.blocks[i], depth + 1);
    }
  }

  void Do(const Stmt& s, int depth) {
    std::string name;
    if (s.value->kind == Expr::Kind::kCall) name = s.value->args[0]->text;
    const std::string line = LineOf(script_, s.line);
    if (name == "print") {
      Add("A line goes to the terminal", line, s.line, depth);
    } else if (name == "log") {
      Add("A line goes to the log", line, s.line, depth);
    } else if (s.value->kind == Expr::Kind::kCall &&
               s.value->args[0]->kind == Expr::Kind::kMember &&
               script::IsListMethod(name)) {
      const std::string list = s.value->args[0]->args[0]->text;
      Add(name == "append"  ? "A value is added to " + list
          : name == "clear" ? list + " is emptied"
                            : "A value is taken out of " + list,
          line, s.line, depth);
    } else if (functions_.count(name) && open_.insert(name).second) {
      // What it does, there where it is called; not again within itself.
      Add("Your " + name + " runs", line, s.line, depth);
      const script::Top& f = *functions_[name];
      const std::set<std::string> outer = std::exchange(objects_, {});
      for (const std::string& p : f.params) {
        if (script::RoleOf(tree_, f, p, kind_) == script::Role::kObject) {
          objects_.insert(p);
        }
      }
      Body(f.body, depth + 1);
      objects_ = outer;
      open_.erase(name);
    } else {
      Add(line, "", s.line, depth);
    }
  }

  void Statement(const Stmt& s, int depth) {
    switch (s.kind) {
      case Stmt::Kind::kAssign:
        return Assign(s, depth);
      case Stmt::Kind::kExpr:
        return Do(s, depth);
      case Stmt::Kind::kIf:
        return If(s, depth);
      case Stmt::Kind::kFor:
      case Stmt::Kind::kWhile:
        return Loop(s, depth);
      case Stmt::Kind::kCpp:
        return Add("Your C++ runs",
                   s.lines.size() == 1
                       ? s.lines[0]
                       : std::to_string(s.lines.size()) + " lines",
                   s.line, depth);
      case Stmt::Kind::kDrop:
        return Add("It is dropped", "it does not go out", s.line, depth);
      case Stmt::Kind::kStop:
        return Add("The stream ends", "nothing is asked for again", s.line,
                   depth);
      case Stmt::Kind::kBreak:
        return Add("The loop is left", "", s.line, depth);
      case Stmt::Kind::kContinue:
        return Add("On with the next turn", "", s.line, depth);
      case Stmt::Kind::kReturn:
        return Add(open_.empty() ? "The work ends here" : "Back from there", "",
                   s.line, depth);
      case Stmt::Kind::kPass:
      case Stmt::Kind::kNote:
        return;  // nothing happens to the buffer
    }
  }

  std::string_view script_;
  const script::Tree& tree_;
  Archetype kind_;
  std::vector<WayStep>& steps_;
  std::map<std::string, const script::Top*> functions_;
  std::set<std::string> objects_;  // the names objects have here
  std::set<std::string> open_;     // those whose steps are being told
};

const Port* First(const Spec& spec, Direction direction) {
  for (const Port& p : spec.ports) {
    if (p.direction == direction) return &p;
  }
  return nullptr;
}

std::string CapsOf(const Port& port) {
  std::string out;
  for (const std::string& f : FormatsOf(port)) {
    out += (out.empty() ? "" : ", ") + f;
  }
  if (out.empty()) out = port.caps == Caps::kAny ? "any caps" : "any format";
  return out + ", agreed with the element before";
}

}  // namespace

std::vector<WayStep> WayOf(const Spec& spec, std::string_view text) {
  std::vector<WayStep> steps;
  const Archetype kind = Resolved(spec);
  const Port* in = First(spec, Direction::kSink);
  const Port* out = First(spec, Direction::kSrc);
  if (in != nullptr) {
    steps.push_back({"Comes in at " + in->name, CapsOf(*in), 0, 0});
  } else {
    steps.push_back({"GStreamer asks for a buffer",
                     "again and again, until the stream ends", 0, 0});
  }
  if (kind == Archetype::kVideoFilter || kind == Archetype::kAudioFilter) {
    steps.push_back({"Opened for writing",
                     "done for you, the same in every one of its kind", 0, 0});
  } else if (kind == Archetype::kSource) {
    steps.push_back({"An empty buffer is made", "all zeros", 0, 0});
  }

  if (text.empty()) {
    steps.push_back({"Your C++ runs", "the work hole", 0, 0});
  } else {
    std::vector<ScriptProblem> problems;
    const script::Tree tree = script::ParseScript(text, problems);
    Teller teller(text, tree, kind, steps);
    for (const script::Top& t : tree.tops) {
      if (t.kind == script::Top::Kind::kHook) teller.Body(t.body, 0);
    }
  }

  if (out == nullptr) {
    steps.push_back({"Ends here", "nothing comes after a sink", 0, 0});
  } else if (kind == Archetype::kVideoFilter ||
             kind == Archetype::kAudioFilter) {
    steps.push_back(
        {"Goes out at " + out->name, "the same one, changed", 0, 0});
  } else {
    steps.push_back({"Goes out at " + out->name, "", 0, 0});
  }
  return steps;
}

}  // namespace gps::forge
