// blocks_test.cc – a script as blocks and back: the same script, the blocks
// family by family, the blocks that are not a script, the palette.
// SPDX-License-Identifier: MIT

#include "forge/blocks/blocks.h"

#include <cstdio>
#include <optional>
#include <string>

#include "forge/script/tests/altered.h"
#include "forge/spec/spec.h"
#include "json/json.h"
#include "testing/check.h"

namespace {

using gps::forge::BlocksOf;
using gps::forge::Caps;
using gps::forge::Direction;
using gps::forge::PaletteOf;
using gps::forge::Port;
using gps::forge::Property;
using gps::forge::PropertyType;
using gps::forge::ScriptOf;
using gps::forge::Spec;

Spec Filter() {
  Spec s;
  s.id = "brighten";
  Port in, out;
  in.name = "sink";
  out.name = "src";
  out.direction = Direction::kSrc;
  in.caps_detail = out.caps_detail = "RGBA";
  s.ports = {in, out};
  Property amount;
  amount.name = "amount";
  amount.type = PropertyType::kInt;
  amount.default_value = "20";
  s.properties = {amount};
  return s;
}

// The blocks' script, or "why: …".
std::string Back(const std::string& json) {
  const auto b = ScriptOf(json);
  return b.why.empty() ? b.script : "why: " + b.why;
}

// The first block in the hook's body whose "block" is this kind, depth first.
const gps::json::Value* Find(const gps::json::Value& v,
                             const std::string& kind) {
  if (v.type == gps::json::Value::Type::kObject) {
    const auto* b = v.Find("block");
    if (b != nullptr && b->text == kind) return &v;
    for (const auto& [key, m] : v.members) {
      if (const auto* found = Find(m, kind)) return found;
    }
  }
  if (v.type == gps::json::Value::Type::kArray) {
    for (const auto& item : v.items) {
      if (const auto* found = Find(item, kind)) return found;
    }
  }
  return nullptr;
}

std::string FamilyOf(const gps::json::Value* v) {
  return v == nullptr ? "" : v->Find("family")->text;
}

}  // namespace

int main() {
  std::puts("-- a script, its blocks, the same script");
  const std::string brighten =
      "# brightens\n"
      "on frame(f):  # every frame\n"
      "    for p in f.pixels():\n"
      "        p.r = clamp(p.r + amount, 0, 255)\n"
      "        if p.x < 2 and not (p.y > 3 or p.x > 9):\n"
      "            p.g += 1\n"
      "        elif p.x == -1:\n"
      "            continue\n"
      "        else:\n"
      "            # nothing\n"
      "            pass\n"
      "    n = (1 + 2) * 3 // 2 % 4\n"
      "    while n > 0:\n"
      "        n -= 1.5\n"
      "    print(\"n is \\\"\", n, f.format)\n"
      "    cpp:\n"
      "        if (n) {\n"
      "\n"
      "        }\n"
      "    return\n"
      "# after\n";
  const auto blocks = BlocksOf(Filter(), brighten);
  GPS_CHECK(blocks.problems.empty() && !blocks.json.empty());
  GPS_CHECK_EQ(Back(blocks.json), brighten);
  GPS_CHECK_EQ(BlocksOf(Filter(), Back(blocks.json)).json, blocks.json);
  for (const char* text :
       {"on buffer(b):\n    drop  # gone\n", "on samples(a):\n    pass\n",
        "on buffer(b):\n    if b.index == 3:\n        stop\n",
        "on frame(f):\n    x = True or False\n    y = \"\"\n",
        "seen = []\n"
        "last = [0.5, 1]\n\n"
        "def keep(v, x):\n    v.append(x)\n"
        "    while len(v) > 5:\n        v.pop(0)\n\n"
        "on frame(f):\n"
        "    keep(last, f.found)\n    last[-1] += 1\n"
        "    for o in f.objects():\n"
        "        if o.label not in seen:\n"
        "            seen.append(o.label)\n"
        "    copy = []\n"
        "    for one in last:\n        copy.append(one * 2)\n"
        "    if \"car\" in seen and sum(last) > max(copy):\n"
        "        seen.clear()\n"
        "    f.pixel(f.width / 2, 3).r = copy[0]\n"
        "    f.pixel(3, 3).g += f.original(-1, 3).b\n"
        "    print(seen, copy.pop(), min(copy))\n"}) {
    GPS_CHECK_EQ(Back(BlocksOf(Filter(), text).json), text);
  }

  std::puts("-- each block's family, shape and words");
  {
    const auto all = gps::json::Parse(blocks.json);
    GPS_CHECK(all.has_value());
    if (all) {
      const auto& hook = all->Find("hooks")->items.at(0);
      GPS_CHECK_EQ(hook.Find("shape")->text, "hat");
      GPS_CHECK_EQ(hook.Find("words")->text, "when a frame comes");
      GPS_CHECK_EQ(hook.Find("note")->text, "every frame");
      GPS_CHECK_EQ(hook.Find("notes")->items.at(0).text, "brightens");
      const auto* loop = Find(hook, "for");
      GPS_CHECK_EQ(FamilyOf(loop), "Frame");
      GPS_CHECK_EQ(loop->Find("shape")->text, "c");
      GPS_CHECK_EQ(FamilyOf(Find(*loop, "set")), "Frame");  // p.r = …
      const auto* clamp = Find(*Find(*loop, "set"), "call");
      GPS_CHECK_EQ(FamilyOf(clamp), "Math");
      const auto* name = Find(*clamp, "name");
      GPS_CHECK_EQ(name->Find("name")->text, "clamp");
      GPS_CHECK_EQ(FamilyOf(Find(*loop, "if")), "Control");
      GPS_CHECK_EQ(Find(*loop, "if")->Find("words")->text, "if else");
      GPS_CHECK_EQ(Find(*Find(*loop, "if"), "op")->Find("shape")->text,
                   "boolean");
      GPS_CHECK_EQ(FamilyOf(Find(hook, "while")), "Control");
      GPS_CHECK_EQ(FamilyOf(Find(hook, "do")), "Output");
      GPS_CHECK_EQ(FamilyOf(Find(hook, "cpp")), "C++");
      GPS_CHECK_EQ(Find(hook, "return")->Find("shape")->text, "cap");
      GPS_CHECK_EQ(Find(hook, "note")->Find("text")->text, "nothing");
      GPS_CHECK_EQ(Find(hook, "note")->Find("line")->text, "10");
      GPS_CHECK_EQ(all->Find("notes")->items.at(0).text, "after");
    }
    const auto amount = gps::json::Parse(
        BlocksOf(Filter(), "on frame(f):\n    x = amount + f.width\n").json);
    GPS_CHECK(amount.has_value());
    if (amount) {
      const auto* op = Find(*amount, "op");
      GPS_CHECK_EQ(FamilyOf(&op->Find("args")->items.at(0)), "Properties");
      GPS_CHECK_EQ(FamilyOf(&op->Find("args")->items.at(1)), "Frame");
    }
  }

  std::puts("-- a change made with blocks is a change of the script");
  {
    std::string json = BlocksOf(Filter(), "on frame(f):\n    n = 20\n").json;
    const size_t at = json.find("\"value\":\"20\"");
    GPS_CHECK(at != std::string::npos);
    json.replace(at, 12, "\"value\":\"30\"");
    GPS_CHECK_EQ(Back(json), "on frame(f):\n    n = 30\n");
  }

  std::puts("-- what cannot be read, and blocks that are not a script");
  {
    const auto bad = BlocksOf(Filter(), "on frame(f):\n    x = (1\n");
    GPS_CHECK(!bad.problems.empty() && bad.json.empty());
    GPS_CHECK_EQ(Back("{"), "why: the blocks are not JSON");
    GPS_CHECK_EQ(Back("{}"), "why: a block has no hooks where one is needed");
    const std::string hook =
        R"({"hooks":[{"block":"hook","name":"frame","param":"f","body":[)";
    GPS_CHECK_EQ(Back(hook + R"({"block":"fly"}]}]})"),
                 "why: \"fly\" is not a block that stands in a body");
    GPS_CHECK_EQ(
        Back(
            hook +
            R"({"block":"set","op":"=","target":{"block":"name","name":"1x"},"value":{"block":"number","value":"1"}}]}]})"),
        "why: \"1x\" is not a name: letters, digits and _");
    GPS_CHECK_EQ(
        Back(
            hook +
            R"({"block":"do","value":{"block":"op","op":"+","args":[{"block":"number","value":"1"}]}}]}]})"),
        "why: \"+\" with 1 values is not an operation");
    GPS_CHECK_EQ(
        Back(
            hook +
            R"({"block":"if","conditions":[{"block":"bool","value":"True"}],"bodies":[]}]}]})"),
        "why: an if block has a body for each condition, and one more for "
        "else");
    GPS_CHECK_EQ(
        Back(
            hook +
            R"({"block":"set","op":"=","target":{"block":"name","name":"if"},"value":{"block":"number","value":"1"}}]}]})"),
        "why: line 2: a value should come here, not `=`");  // `if` is a word
                                                            // of the language
    GPS_CHECK_EQ(Back(hook + R"({"block":"note","text":"a\nb"}]}]})"),
                 "why: a note is one line of text");
    GPS_CHECK_EQ(Back(hook + R"(]}]})"), "on frame(f):\n    pass\n");
  }

  std::puts("-- the palette: the blocks a kind is written with");
  {
    const auto palette = gps::json::Parse(PaletteOf(Filter()));
    GPS_CHECK(palette.has_value() &&
              palette->type == gps::json::Value::Type::kArray);
    int found = 0;
    if (palette) {
      for (const auto& entry : palette->items) {
        GPS_CHECK(entry.Find("block")->type == gps::json::Value::Type::kObject);
        const std::string script = entry.Find("script")->text;
        const auto& block = *entry.Find("block");
        if (script == "for p in f.pixels():") {
          ++found;
          GPS_CHECK_EQ(block.Find("block")->text, "for");
          GPS_CHECK_EQ(FamilyOf(&block), "Frame");
          GPS_CHECK(block.Find("body")->items.empty());
        }
        if (script == "p.r") {
          ++found;
          GPS_CHECK_EQ(block.Find("block")->text, "member");
          GPS_CHECK_EQ(FamilyOf(&block), "Frame");
          GPS_CHECK_EQ(entry.Find("inside")->text, "for p in f.pixels():");
        }
        if (script == "amount") {
          ++found;
          GPS_CHECK_EQ(FamilyOf(&block), "Properties");
        }
        if (script == "on frame(f):") {
          ++found;
          GPS_CHECK_EQ(block.Find("shape")->text, "hat");
        }
        if (script == "# a note") {
          ++found;
          GPS_CHECK_EQ(block.Find("block")->text, "note");
        }
        GPS_CHECK(script != "p.gray");  // RGBA has no gray
      }
    }
    GPS_CHECK_EQ(found, 5);
    Spec general = Filter();
    general.ports.push_back(general.ports[0]);
    general.ports.back().name = "other";
    GPS_CHECK_EQ(PaletteOf(general), "[]");
  }
  std::puts("-- what stands at the left edge, and the script's own blocks");
  {
    const std::string own =
        "# seen\ncount = 0\n\ndef dim(p, by):\n    p.r -= by\n\n"
        "def twice(x):\n    return x * 2\n\non frame(f):\n    count += 1\n"
        "    for p in f.pixels():\n        dim(p, twice(count))\n";
    const std::string json = BlocksOf(Filter(), own).json;
    GPS_CHECK_EQ(Back(json), own);
    const auto all = gps::json::Parse(json);
    const auto& tops = all->Find("hooks")->items;
    GPS_CHECK_EQ(tops[0].Find("phrase")->text, "keep {name}, at first {value}");
    GPS_CHECK_EQ(tops[1].Find("item")->text, "p");
    GPS_CHECK_EQ(tops[1].Find("params")->text, "by");
    GPS_CHECK_EQ(tops[1].Find("phrase")->text,
                 "define {name} for a pixel, with {params}");
    GPS_CHECK_EQ(tops[2].Find("phrase")->text, "define {name} with {params}");
    GPS_CHECK_EQ(tops[3]
                     .Find("body")
                     ->items[1]
                     .Find("body")
                     ->items[0]
                     .Find("phrase")
                     ->text,
                 "do dim with the pixel, {value/args/1}");
    GPS_CHECK_EQ(tops[2].Find("body")->items[0].Find("phrase")->text,
                 "answer with {value}");
    GPS_CHECK_EQ(
        FamilyOf(&tops[3].Find("body")->items[1].Find("body")->items[0]),
        "Functions");
    const auto palette = gps::json::Parse(PaletteOf(Filter(), own));
    std::string found;
    for (const auto& entry : palette->items) {
      if (entry.Find("family")->text == "Functions") {
        found += entry.Find("script")->text + "|";
      }
    }
    GPS_CHECK_EQ(found, "def my_function():|return 0|dim(p, 0)|twice(0)|");
    GPS_CHECK_EQ(
        Back(R"({"hooks":[{"block":"function","name":"a","params":"x,,y",)"
             R"("body":[]}]})"),
        "why: \"x,,y\" is not a list of names: `x`, or `x, y`");
    GPS_CHECK_EQ(Back(R"({"hooks":[{"block":"set","name":"a"}]})"),
                 "why: \"set\" is not a block that stands at the left edge");
  }
  std::puts("-- names are said only where one could be taken for another");
  {
    const std::string two =
        "on frame(f):\n    for p in f.pixels():\n"
        "        for q in f.pixels():\n            p.r = q.r\n";
    const std::string json = BlocksOf(Filter(), two).json;
    for (const char* said :
         {"when a frame comes, call it {param}",
          "for each pixel {variable} of {in/callee/of}", "red of {of}"}) {
      GPS_CHECK(gps::testing::Contains(json, said));
    }
    const std::string turns = BlocksOf(Filter(),
                                       "on frame(f):\n    for i in range(3):\n"
                                       "        pass\n"
                                       "    for i in range(1, 4):\n"
                                       "        pass\n")
                                  .json;
    GPS_CHECK(gps::testing::Contains(turns, "\"repeat {in/args/0} times\""));
    GPS_CHECK(gps::testing::Contains(turns,
                                     "count {variable} from {in/args/0} to "
                                     "just before {in/args/1}"));
    GPS_CHECK(gps::testing::Contains(PaletteOf(Filter()),
                                     "\"about\":\"A frame is one picture"));
  }
  std::puts("-- each block's sentence, its slots named by where they are");
  {
    const auto all = gps::json::Parse(
        BlocksOf(
            gps::forge::Starter("v", "V", gps::forge::Archetype::kVideoFilter),
            "on frame(f):\n    for p in f.pixels():\n"
            "        p.r = clamp(p.r + 1, 0, 255)\n"
            "    for i in range(3):\n        log(\"i\", i)\n"
            "    if f.width > 2:\n        pass\n    else:\n"
            "        n = 1\n")
            .json);
    GPS_CHECK(all.has_value());
    const auto& body = all->Find("hooks")->items[0].Find("body")->items;
    auto phrase = [](const gps::json::Value& v) {
      return v.Find("phrase")->text;
    };
    {  // what a detector found, and its pixels: no name is said
      const auto found = gps::json::Parse(
          BlocksOf(gps::forge::Starter("e", "E",
                                       gps::forge::Archetype::kVideoFilter),
                   "def hide(o):\n    for p in o.pixels():\n        p.r = 0\n\n"
                   "on frame(f):\n    for o in f.objects():\n"
                   "        n = o.width - f.width\n        hide(o)\n")
              .json);
      const auto& tops = found->Find("hooks")->items;
      GPS_CHECK_EQ(phrase(tops[0]),
                   "define {name} for an object, with {params}");
      GPS_CHECK_EQ(phrase(tops[0].Find("body")->items[0]),
                   "for each pixel of the object");
      const auto& each = tops[1].Find("body")->items[0];
      GPS_CHECK_EQ(phrase(each), "for each object found");
      const auto& steps = each.Find("body")->items;
      GPS_CHECK_EQ(phrase(steps[0].Find("value")->Find("args")->items[0]),
                   "object width");
      GPS_CHECK_EQ(phrase(steps[0].Find("value")->Find("args")->items[1]),
                   "frame width");
      GPS_CHECK_EQ(phrase(steps[1]), "do hide with the object");
    }
    GPS_CHECK_EQ(phrase(all->Find("hooks")->items[0]), "when a frame comes");
    GPS_CHECK_EQ(phrase(body[0]), "for each pixel");
    const gps::json::Value& set = body[0].Find("body")->items[0];
    GPS_CHECK_EQ(phrase(set), "set {target} to {value}");
    GPS_CHECK_EQ(phrase(*set.Find("target")), "red");
    GPS_CHECK_EQ(phrase(*set.Find("value")),
                 "keep {args/0} between {args/1} and {args/2}");
    GPS_CHECK_EQ(set.Find("value")->Find("script")->text,
                 "clamp(p.r + 1, 0, 255)");
    GPS_CHECK_EQ(phrase(body[1]),
                 "repeat {in/args/0} times, counting in {variable}");
    GPS_CHECK_EQ(phrase(body[1].Find("body")->items[0]),
                 "write to the log {value/args/0} {value/args/1}");
    GPS_CHECK_EQ(body[2].Find("phrases")->items[0].text, "if {conditions/0}");
    GPS_CHECK_EQ(body[2].Find("phrases")->items[1].text, "otherwise");
  }

  std::puts("-- whatever is typed has blocks and words, or none");
  for (unsigned seed = 0; seed < 1500; ++seed) {
    const std::string script = gps::forge::Altered(seed);
    (void)BlocksOf(Filter(), script);
    if (seed % 10 == 0) (void)PaletteOf(Filter(), script);
  }
  return gps::testing::Finish("blocks_test");
}
