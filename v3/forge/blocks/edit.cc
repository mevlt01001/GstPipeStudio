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

// The body is in a loop over the same as this one.
bool InLoop(Value& all, const std::string& body, const Value& loop) {
  for (size_t at = body.rfind('/'); at != std::string::npos && at > 0;
       at = body.rfind('/', at - 1)) {
    const Value* v = At(all, body.substr(0, at));
    if (v == nullptr || v->type != Value::Type::kObject) continue;
    if (!Over(*v).empty() && Over(*v) == Over(loop)) return true;
  }
  return false;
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

bool Uses(const Value& v, const std::string& name) {
  const Value* its = v.Find("name");
  if (Is(v, "name") && its != nullptr && its->text == name) return true;
  return std::any_of(v.items.begin(), v.items.end(),
                     [&](const Value& i) { return Uses(i, name); }) ||
         std::any_of(v.members.begin(), v.members.end(),
                     [&](const auto& m) { return Uses(m.second, name); });
}

// In a function, a step that works on a loop's item (p) works on one the
// function is given: it is given it now, in place of a lone name it does not
// use. false: not in a function, or in one that is given what is looped over.
bool GivenItem(Value& all, const std::string& body, const Value& loop) {
  const size_t end = body.find('/', std::string_view("/hooks/").size());
  Value* function = At(all, body.substr(0, end));
  const Value* item = loop.Find("variable");
  if (function == nullptr || !Is(*function, "function") || item == nullptr) {
    return false;
  }
  Value* params = At(*function, "/params");
  const Value* its_body = function->Find("body");
  if (params == nullptr || its_body == nullptr) return false;
  const std::vector<std::string> names = NamesIn(params->text);
  const auto given = [&](const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
  };
  if (given(item->text)) return true;
  const std::string over = Over(loop);  // "f.pixels()"
  if (given(over.substr(0, over.find('.')))) return false;
  const bool alone = names.size() == 1 && !Uses(*its_body, names[0]);
  params->text = alone ? item->text : params->text + ", " + item->text;
  return true;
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

// What stands at the left edge got another name, or what it is given did: its
// uses follow. The answer says why the name cannot be.
std::optional<std::string> Follow(Value& all, const std::string& slot,
                                  const std::string& was,
                                  const std::string& now) {
  const size_t slash = slot.rfind('/');
  const std::string owner = slot.substr(0, slash), key = slot.substr(slash + 1);
  if (!IsTop(owner) || was == now) return std::nullopt;
  if (key == "name") {
    for (const Value& top : At(all, "/hooks")->items) {
      const Value* name = top.Find("name");
      if (name != nullptr && name->text == now) {
        return "`" + now + "` is taken: give it another name";
      }
    }
    Rename(all, was, now);
  } else if (key == "param" || key == "params") {
    const std::vector<std::string> from = NamesIn(was), to = NamesIn(now);
    Value* body = At(all, owner + "/body");
    if (body == nullptr || from.size() != to.size()) return std::nullopt;
    for (size_t i = 0; i < from.size(); ++i) {  // by way of a name no one has
      Rename(*body, from[i], "," + std::to_string(i));
    }
    for (size_t i = 0; i < to.size(); ++i) {
      Rename(*body, "," + std::to_string(i), to[i]);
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
  const Value* wrapped = word->Find("wrapped");
  if (wrapped != nullptr && !InLoop(*all, into, *wrapped) &&
      !GivenItem(*all, into, *wrapped)) {
    block = wrapped;
  }
  if (auto why = Put(*all, into, index, *block)) return Refused(*why);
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
  Value moved = std::exchange(*v, Value{});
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
