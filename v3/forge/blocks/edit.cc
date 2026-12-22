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
    if (v != nullptr && v->type == Value::Type::kObject && !Over(*v).empty() &&
        Over(*v) == Over(loop)) {
      return true;
    }
  }
  return false;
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
         pointer[slash + 1] <= '9' && !pointer.starts_with("/hooks/0/notes") &&
         pointer.find('/', 1) != slash;  // not the hook itself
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
  if (shape->text == "reporter" || shape->text == "boolean") {
    block = word->Find("set");
    if (block == nullptr) {
      return Refused(
          "This block is a value, not a step: drop it on a round place in "
          "another block");
    }
  }
  const Value* wrapped = word->Find("wrapped");
  if (wrapped != nullptr && !InLoop(*all, body, *wrapped)) block = wrapped;
  if (auto why = Put(*all, body, index, *block)) return Refused(*why);
  return ScriptFrom(*all);
}

BlocksScript TakeBlock(std::string_view blocks, const std::string& statement) {
  auto all = json::Parse(std::string(blocks));
  Value* v = all ? At(*all, statement) : nullptr;
  if (!IsStatement(v, statement)) {
    return Refused("there is no block at " + statement);
  }
  *v = Value{};
  DropHoles(*all);
  return ScriptFrom(*all);
}

BlocksScript MoveBlock(std::string_view blocks, const std::string& statement,
                       const std::string& body, int index) {
  auto all = json::Parse(std::string(blocks));
  Value* v = all ? At(*all, statement) : nullptr;
  if (!IsStatement(v, statement)) {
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
