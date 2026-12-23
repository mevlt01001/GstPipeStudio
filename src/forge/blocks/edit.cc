// edit.cc – see edit.h.
// SPDX-License-Identifier: MIT
#include "forge/blocks/edit.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forge/blocks/blocks.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "json/json.h"

namespace gps::forge {
namespace {

using json::Value;

// all is this module's own copy: what stands there may be changed.
Value* At(Value& all, const std::string& pointer) {
  return const_cast<Value*>(json::At(all, pointer));
}

bool IsPass(const Value& block) {
  const Value* kind = block.Find("block");
  return kind != nullptr && kind->text == "pass";
}

// What a new element's `pass` says (StarterScript): not the author's words.
bool IsHint(const std::string& note) {
  for (const Archetype kind :
       {Archetype::kVideoFilter, Archetype::kAudioFilter, Archetype::kTransform,
        Archetype::kSource, Archetype::kSink}) {
    Spec spec;
    spec.archetype = kind;
    if (StarterScript(spec).find("# " + note + "\n") != std::string::npos) {
      return true;
    }
  }
  return false;
}

Value TextValue(std::string text) {
  Value v;
  v.type = Value::Type::kString;
  v.text = std::move(text);
  return v;
}

BlocksScript ScriptFrom(const Value& all) {
  return ScriptOf(json::Writer().value(all).str());
}

BlocksScript Refused(std::string why) { return {"", std::move(why)}; }

// Why a block cannot go there, or nullopt when it now does.
std::optional<std::string> Put(Value& all, const std::string& body, int index,
                               Value block) {
  Value* list = At(all, body);
  if (list == nullptr || list->type != Value::Type::kArray) {
    return "there is no body at " + body;
  }
  if (list->items.size() == 1 && IsPass(list->items[0])) {
    const Value* said = list->items[0].Find("note");
    const std::string note = said == nullptr ? "" : said->text;
    list->items.clear();
    if (!note.empty() && !IsHint(note)) {
      Value kept;
      kept.type = Value::Type::kObject;
      kept.members.emplace_back("block", TextValue("note"));
      kept.members.emplace_back("text", TextValue(note));
      list->items.push_back(std::move(kept));
      index = std::max(index, 1);
    }
  }
  const auto size = static_cast<int>(list->items.size());
  list->items.insert(list->items.begin() + std::clamp(index, 0, size),
                     std::move(block));
  return std::nullopt;
}

bool Is(const Value& block, const char* kind) {
  const Value* m = block.Find("block");
  return m != nullptr && m->text == kind;
}

std::string Over(const Value& loop) {  // what a for block goes over
  const Value* in = loop.Find("in");
  const Value* script = in == nullptr ? nullptr : in->Find("script");
  return script == nullptr ? "" : script->text;
}

// "pixels" of "f.pixels()" and of "o.pixels()"; "" when it walks no such thing.
std::string WalkedIn(const std::string& over) {
  const size_t dot = over.find('.');
  return dot == std::string::npos || !over.ends_with("()")
             ? ""
             : over.substr(dot + 1, over.size() - dot - 3);
}

// The innermost loop around this body that hands out the same: pixels, be they
// the frame's or an object's.
Value* LoopAround(Value& all, const std::string& body,
                  const std::string& walked) {
  for (size_t at = body.rfind('/'); at != std::string::npos && at > 0;
       at = body.rfind('/', at - 1)) {
    Value* v = At(all, body.substr(0, at));
    if (v == nullptr || v->type != Value::Type::kObject) continue;
    if (!walked.empty() && WalkedIn(Over(*v)) == walked) return v;
  }
  return nullptr;
}

std::vector<std::string> NamesIn(const std::string& text) {
  std::vector<std::string> names(1);
  for (const char c : text) {
    if (c == ',') {
      names.emplace_back();
    } else if (c != ' ') {
      names.back() += c;
    }
  }
  return names;
}

// A value's text as the value block it is.
std::optional<Value> ValueBlock(const std::string& text) {
  if (text.find_first_of("\r\n") != std::string::npos) return std::nullopt;
  const ScriptBlocks read =
      BlocksOf(Spec{}, "on frame(f):\n    gps_value = " + text + "\n");
  auto all = json::Parse(read.json);
  Value* v = all ? At(*all, "/hooks/0/body/0/value") : nullptr;
  if (v == nullptr) return std::nullopt;
  return *v;
}

// Every use of a name in these blocks; C++ lines are the author's.
void Rename(Value& v, const std::string& was, const std::string& now) {
  if (Is(v, "name")) {
    Value* name = At(v, "/name");
    if (name != nullptr && name->text == was) name->text = now;
    return;
  }
  for (Value& item : v.items) Rename(item, was, now);
  for (auto& [key, member] : v.members) Rename(member, was, now);
}

bool Uses(const Value& v, const std::string& name) {
  if (Is(v, "name")) {
    const Value* its = v.Find("name");
    return its != nullptr && its->text == name;
  }
  return std::any_of(v.items.begin(), v.items.end(),
                     [&](const Value& i) { return Uses(i, name); }) ||
         std::any_of(v.members.begin(), v.members.end(),
                     [&](const auto& m) { return Uses(m.second, name); });
}

// Calls of a function follow what it is given: each new place takes what was
// at an old one (-1: value instead).
void Recall(Value& v, const std::string& function, const std::vector<int>& from,
            const Value& value) {
  for (Value& item : v.items) Recall(item, function, from, value);
  for (auto& [key, member] : v.members) Recall(member, function, from, value);
  const Value* name = At(v, "/callee/name");
  Value* args = At(v, "/args");
  if (name == nullptr || name->text != function || args == nullptr) return;
  std::vector<Value> now;
  for (const int place : from) {
    const bool held =
        place >= 0 && place < static_cast<int>(args->items.size());
    now.push_back(held ? args->items[static_cast<size_t>(place)] : value);
  }
  args->items = std::move(now);
}

// "x, y"; none for "".
std::vector<std::string> ParamsOf(const Value& function) {
  std::vector<std::string> names;
  if (const Value* item = function.Find("item")) names.push_back(item->text);
  const Value* params = function.Find("params");
  if (params != nullptr && !params->text.empty()) {
    for (std::string& n : NamesIn(params->text)) names.push_back(std::move(n));
  }
  return names;
}

// In a function, a step that works on a loop's item (p) works on one the
// function is given: it is given it now, and so are its calls. false: not in a
// function, or in one that is given what is looped over.
bool GivenItem(Value& all, const std::string& body, const Value& loop) {
  const size_t end = body.find('/', std::string_view("/hooks/").size());
  Value* function = At(all, body.substr(0, end));
  const Value* item = loop.Find("variable");
  if (function == nullptr || !Is(*function, "function") || item == nullptr) {
    return false;
  }
  Value* params = At(*function, "/params");
  const Value* name = function->Find("name");
  if (params == nullptr || name == nullptr) return false;
  const std::vector<std::string> names = ParamsOf(*function);
  const auto given = [&](const std::string& n) {
    return std::find(names.begin(), names.end(), n) != names.end();
  };
  if (given(item->text)) return true;
  const std::string over = Over(loop);  // "f.pixels()"
  if (given(over.substr(0, over.find('.')))) return false;
  params->text = item->text + (params->text.empty() ? "" : ", ") + params->text;
  std::vector<int> from{-1};
  for (size_t i = 0; i < names.size(); ++i) from.push_back(static_cast<int>(i));
  if (const auto value = ValueBlock(item->text)) {
    Recall(all, std::string(name->text), from, *value);
  }
  return true;
}

// Where the hook stands in "hooks"; past the end when there is none.
size_t HookAt(const Value& all) {
  const Value* tops = all.Find("hooks");
  size_t at = 0;
  while (tops != nullptr && at < tops->items.size() &&
         !Is(tops->items[at], "hook")) {
    ++at;
  }
  return at;
}

// What a function is given one of, by its name: an object's, a pixel's.
const Value* ItemOf(const Value& top, const std::string& walked) {
  const Value* of = top.Find("item_of");
  return of != nullptr && of->text == walked ? top.Find("item") : nullptr;
}

// A loop over pixels goes over those of the object it comes to stand in: of
// the frame's where it stands in none.
void Aim(Value& all, const std::string& body, const Value* top, Value& loop) {
  if (WalkedIn(Over(loop)) != "pixels") return;
  const Value* of = nullptr;
  if (const Value* around = LoopAround(all, body, "objects")) {
    of = around->Find("variable");
  } else if (top != nullptr) {
    of = ItemOf(*top, "objects");
  }
  if (of == nullptr) {
    of = At(all, "/hooks/" + std::to_string(HookAt(all)) + "/param");
  }
  Value* in = At(loop, "/in");
  if (of == nullptr || in == nullptr) return;
  if (auto over = ValueBlock(of->text + ".pixels()")) *in = std::move(*over);
}

// A step that works on the item of this loop (or of a function), as it is in
// that body: on the item there is there, or else with the loop around it.
Value Settled(Value& all, const std::string& body, Value loop, Value step) {
  const Value* item = loop.Find("variable");
  if (item == nullptr) return step;
  const std::string was = item->text;
  const size_t end = body.find('/', std::string_view("/hooks/").size());
  const std::string walked = WalkedIn(Over(loop));
  const Value* top = At(all, body.substr(0, end));
  const Value* there = nullptr;
  if (const Value* around = LoopAround(all, body, walked)) {
    there = around->Find("variable");
  } else if (top != nullptr) {
    there = ItemOf(*top, walked);
  }
  if (there != nullptr) {
    Rename(step, was, there->text);
    return step;
  }
  Aim(all, body, top, loop);
  if (GivenItem(all, body, loop)) return step;
  if (Value* steps = At(loop, "/body")) {
    steps->items.clear();
    steps->items.push_back(std::move(step));
  }
  return loop;
}

// The loop whose item the block at this place works on: one around it, or the
// one its function's item comes from. nullopt when it works on none.
std::optional<Value> LoopOf(Value& all, const std::string& statement,
                            const Value& block) {
  for (size_t at = statement.rfind('/'); at != std::string::npos && at > 0;
       at = statement.rfind('/', at - 1)) {
    const Value* v = At(all, statement.substr(0, at));
    if (v == nullptr || v->type != Value::Type::kObject) continue;
    const Value* item = v->Find("variable");
    const std::string over = Over(*v);
    if (item != nullptr && Uses(block, item->text) && !WalkedIn(over).empty()) {
      return *v;
    }
    item = v->Find("item");
    const std::string hook = "/hooks/" + std::to_string(HookAt(all));
    const Value* given = At(all, hook + "/param");
    const Value* of = v->Find("item_of");
    if (item == nullptr || given == nullptr || of == nullptr ||
        !Uses(block, item->text)) {
      continue;
    }
    const ScriptBlocks read = BlocksOf(
        Spec{}, "on frame(f):\n    for " + item->text + " in " + given->text +
                    "." + of->text + "():\n        pass\n");
    auto made = json::Parse(read.json);
    if (Value* loop = made ? At(*made, "/hooks/0/body/0") : nullptr) {
      return *loop;
    }
  }
  return std::nullopt;
}

// A step that means something only in a repeat, or only in a function.
std::optional<std::string> Homeless(Value& all, const std::string& body,
                                    const Value& word) {
  const Value* inside = word.Find("inside");
  const Value* shape = word.Find("shape");
  if (inside == nullptr || shape == nullptr || shape->text != "cap" ||
      inside->text.empty()) {
    return std::nullopt;
  }
  const bool function = inside->text.starts_with("def ");
  for (size_t at = body.rfind('/'); at != std::string::npos && at > 0;
       at = body.rfind('/', at - 1)) {
    const Value* v = At(all, body.substr(0, at));
    if (v == nullptr || v->type != Value::Type::kObject) continue;
    if (function ? Is(*v, "function") : Is(*v, "for") || Is(*v, "while")) {
      return std::nullopt;
    }
  }
  return function ? "This block goes inside a \"define\" block"
                  : "This block goes inside a \"repeat\" or \"for each\" block";
}

// The place a moved block left: null, which no block is.
void DropHoles(Value& v) {
  std::erase_if(v.items, [](const Value& item) {
    return item.type == Value::Type::kNull;
  });
  for (Value& item : v.items) DropHoles(item);
  for (auto& member : v.members) DropHoles(member.second);
}

bool IsStatement(const Value* v, const std::string& pointer) {
  const size_t slash = pointer.rfind('/');
  return v != nullptr && v->type == Value::Type::kObject &&
         v->Find("block") != nullptr && slash != std::string::npos &&
         slash + 1 < pointer.size() && pointer[slash + 1] >= '0' &&
         pointer[slash + 1] <= '9';
}

// It stands at the left edge: "/hooks/1".
bool IsTop(const std::string& pointer) {
  return pointer.starts_with("/hooks/") &&
         pointer.find('/', 7) == std::string::npos;
}

// A block for the left edge: what is kept first, then functions, then the
// hook. Its name is made another one when it is there already.
std::optional<std::string> PutTop(Value& all, Value block) {
  Value* tops = At(all, "/hooks");
  Value* name = At(block, "/name");
  if (tops == nullptr || name == nullptr) return "there is no script here";
  const std::string wanted = name->text;
  const auto taken = [&](const std::string& n) {
    return std::any_of(tops->items.begin(), tops->items.end(),
                       [&](const Value& t) {
                         const Value* its = t.Find("name");
                         return its != nullptr && its->text == n;
                       });
  };
  for (int n = 2; taken(name->text); ++n) {
    name->text = wanted + "_" + std::to_string(n);
  }
  size_t at = HookAt(all);
  if (Is(block, "keep")) {
    at = 0;
    while (at < tops->items.size() && Is(tops->items[at], "keep")) ++at;
  }
  tops->items.insert(tops->items.begin() + static_cast<std::ptrdiff_t>(at),
                     std::move(block));
  return std::nullopt;
}

// What stands at the left edge got another name, or what it is given did: its
// uses follow. The answer says why the name cannot be.
std::optional<std::string> Follow(Value& all, const std::string& slot,
                                  const std::string& was,
                                  const std::string& now) {
  const size_t slash = slot.rfind('/');
  const std::string owner = slot.substr(0, slash), key = slot.substr(slash + 1);
  if (was == now) return std::nullopt;
  if (key == "variable") {  // a loop's: its steps follow
    if (Value* body = At(all, owner + "/body")) Rename(*body, was, now);
  }
  if (!IsTop(owner)) return std::nullopt;
  if (key == "name") {
    for (const Value& top : At(all, "/hooks")->items) {
      const Value* name = top.Find("name");
      if (name != nullptr && name->text == now) {
        return "`" + now + "` is taken: give it another name";
      }
    }
    Rename(all, was, now);
  } else if (key == "params" || key == "param" || key == "item") {
    const std::vector<std::string> from =
        was.empty() ? std::vector<std::string>{} : NamesIn(was);
    const std::vector<std::string> to =
        now.empty() ? std::vector<std::string>{} : NamesIn(now);
    Value* body = At(all, owner + "/body");
    if (body == nullptr) return std::nullopt;
    if (from.size() == to.size()) {
      for (size_t i = 0; i < from.size(); ++i) {  // by way of a name no one has
        Rename(*body, from[i], "," + std::to_string(i));
      }
      for (size_t i = 0; i < to.size(); ++i) {
        Rename(*body, "," + std::to_string(i), to[i]);
      }
      return std::nullopt;
    }
    const Value* function = At(all, owner);
    const Value* name = function->Find("name");
    const int item = function->Find("item") == nullptr ? 0 : 1;
    std::vector<int> places;  // where each was: by its name
    if (item == 1) places.push_back(0);
    for (const std::string& n : to) {
      const auto it = std::find(from.begin(), from.end(), n);
      places.push_back(
          it == from.end() ? -1 : item + static_cast<int>(it - from.begin()));
    }
    const auto zero = ValueBlock("0");
    if (name != nullptr && zero) {
      Recall(all, std::string(name->text), places, *zero);
    }
  }
  return std::nullopt;
}

}  // namespace

BlocksScript PutBlock(std::string_view blocks, const std::string& body,
                      int index, std::string_view block) {
  auto all = json::Parse(std::string(blocks));
  auto one = json::Parse(std::string(block));
  if (!all || !one) return Refused("the blocks are not JSON");
  if (auto why = Put(*all, body, index, std::move(*one))) return Refused(*why);
  return ScriptFrom(*all);
}

BlocksScript PutWord(std::string_view blocks, const std::string& body,
                     int index, std::string_view entry) {
  auto all = json::Parse(std::string(blocks));
  const auto word = json::Parse(std::string(entry));
  if (!all || !word) return Refused("the blocks are not JSON");
  const Value* shape = word->Find("shape");
  const Value* block = word->Find("block");
  if (shape == nullptr || block == nullptr) {
    return Refused("this is not a block of the palette");
  }
  if (shape->text == "top") {
    if (auto why = PutTop(*all, *block)) return Refused(*why);
    return ScriptFrom(*all);
  }
  const std::string into =
      body.empty() ? "/hooks/" + std::to_string(HookAt(*all)) + "/body" : body;
  if (shape->text == "reporter" || shape->text == "boolean") {
    block = word->Find("set");
    if (block == nullptr) {
      return Refused(
          "This block is a value, not a step: drop it on a round place in "
          "another block");
    }
  }
  if (auto why = Homeless(*all, into, *word)) return Refused(*why);
  const Value* wrapped = word->Find("wrapped");
  Value step =
      wrapped == nullptr ? *block : Settled(*all, into, *wrapped, *block);
  if (auto why = Put(*all, into, index, std::move(step))) return Refused(*why);
  return ScriptFrom(*all);
}

BlocksScript TakeBlock(std::string_view blocks, const std::string& statement) {
  auto all = json::Parse(std::string(blocks));
  Value* v = all ? At(*all, statement) : nullptr;
  if (!IsStatement(v, statement)) {
    return Refused("there is no block at " + statement);
  }
  if (Is(*v, "hook")) {
    return Refused("This block stays: it is where the work begins");
  }
  *v = Value{};
  DropHoles(*all);
  return ScriptFrom(*all);
}

BlocksScript MoveBlock(std::string_view blocks, const std::string& statement,
                       const std::string& body, int index) {
  auto all = json::Parse(std::string(blocks));
  Value* v = all ? At(*all, statement) : nullptr;
  if (!IsStatement(v, statement) || IsTop(statement)) {
    return Refused("there is no block at " + statement);
  }
  if (body.starts_with(statement + "/")) {
    return Refused("a block does not go into itself");
  }
  const auto loop = LoopOf(*all, statement, *v);
  Value moved = std::exchange(*v, Value{});
  if (loop) moved = Settled(*all, body, *loop, std::move(moved));
  if (auto why = Put(*all, body, index, std::move(moved))) return Refused(*why);
  DropHoles(*all);
  return ScriptFrom(*all);
}

BlocksScript ChangeSlot(std::string_view blocks, const std::string& slot,
                        const std::string& text) {
  auto all = json::Parse(std::string(blocks));
  Value* v = all ? At(*all, slot) : nullptr;
  if (v == nullptr) return Refused("there is no slot at " + slot);
  if (v->type == Value::Type::kString) {
    if (auto why = Follow(*all, slot, v->text, text)) return Refused(*why);
    v->text = text;
  } else if (v->type == Value::Type::kArray && slot.ends_with("/lines")) {
    v->items.clear();
    size_t at = 0;
    while (at <= text.size()) {
      const size_t end = std::min(text.find('\n', at), text.size());
      Value line;
      line.type = Value::Type::kString;
      line.text = text.substr(at, end - at);
      v->items.push_back(std::move(line));
      at = end + 1;
    }
  } else if (v->type == Value::Type::kObject) {
    auto value = ValueBlock(text);
    if (!value) return Refused("\"" + text + "\" is not a value");
    *v = std::move(*value);
  } else {
    return Refused("there is no slot at " + slot);
  }
  return ScriptFrom(*all);
}

}  // namespace gps::forge
