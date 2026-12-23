// parts_test.cc – a file read as parts and written back; the kinds' parts.
// SPDX-License-Identifier: MIT
#include "forge/parts/parts.h"

#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"
#include "testing/check.h"

using gps::forge::Archetype;
using gps::forge::Part;
using gps::forge::PartKind;

namespace {

std::string Problem(const std::string& source) {
  const auto read = gps::forge::ReadParts(source);
  const auto* why = std::get_if<std::string>(&read);
  return why ? *why : "";
}

}  // namespace

int main() {
  std::puts("-- read and write back");
  const std::string file =
      "// gps:frozen head\n#include <x>\n// gps:end head\n"
      "    // gps:hole work\n        return 1;\n\n    // gps:end work\n"
      "\n// gps:frozen tail\n// gps:end tail\n";
  GPS_CHECK(gps::forge::HasParts(file));
  const auto read = gps::forge::ReadParts(file);
  GPS_CHECK(std::holds_alternative<std::vector<Part>>(read));
  const auto& parts = std::get<std::vector<Part>>(read);
  GPS_CHECK_EQ(parts.size(), 3U);
  GPS_CHECK_EQ(parts[1].name, "work");
  GPS_CHECK(parts[1].kind == PartKind::kHole);
  GPS_CHECK_EQ(parts[1].text, "        return 1;\n\n");
  GPS_CHECK_EQ(parts[1].first_line, 5);
  GPS_CHECK_EQ(parts[2].text, "");
  GPS_CHECK(gps::forge::Find(parts, "tail") == &parts[2]);
  const std::string again = gps::forge::WriteParts(parts);
  GPS_CHECK(std::get<std::vector<Part>>(gps::forge::ReadParts(again))[1].text ==
            parts[1].text);
  GPS_CHECK(gps::forge::ReadParts("a\r\n").index() == 1);
  auto edited = parts;
  GPS_CHECK(!gps::forge::SetHole(edited, "work", "        return 2;"));
  GPS_CHECK_EQ(edited[1].text, "        return 2;\n");
  const auto frozen = gps::forge::SetHole(edited, "head", "x");
  GPS_CHECK_EQ(frozen.value_or(""),
               "the part head is frozen: the studio writes it from the "
               "definition");
  const auto none = gps::forge::SetHole(edited, "nope", "x");
  GPS_CHECK_EQ(none.value_or(""), "there is no part nope");

  const auto marker = gps::forge::SetHole(
      edited, "work", "int x;\n  // gps:end work\nint y;\n");
  GPS_CHECK_EQ(marker.value_or(""),
               "`// gps:end work` cannot be written in work: such lines mark "
               "where the file's parts begin and end");
  GPS_CHECK_EQ(edited[1].text, "        return 2;\n");

  std::puts("-- broken markers: the holes' text is found again");
  {
    std::vector<Part> whole;
    for (const auto& p : gps::forge::PartsOf(Archetype::kVideoFilter)) {
      const std::string text(p.name);
      whole.push_back({text, p.kind, text + ";\n", 0});
    }
    const std::string good = gps::forge::WriteParts(whole);
    const auto salvaged = [&](const std::string& was, const std::string& now) {
      std::string broken = good;
      const auto at = broken.find(was);
      GPS_CHECK(at != std::string::npos);
      broken.replace(at, was.size(), now);
      const auto parts =
          gps::forge::SalvageParts(Archetype::kVideoFilter, broken);
      GPS_CHECK_EQ(parts.size(), whole.size());
      return gps::forge::Find(parts, "includes")->text + "|" +
             gps::forge::Find(parts, "work")->text + "|" +
             gps::forge::Find(parts, "helpers")->text;
    };
    const std::string all = "includes;\n|work;\n|helpers;\n";
    GPS_CHECK_EQ(salvaged("// gps:hole work\n", ""), all);
    GPS_CHECK_EQ(salvaged("// gps:end work\n", ""), all);
    GPS_CHECK_EQ(
        salvaged("// gps:hole work\nwork;\n// gps:end work\n", "work;\n"), all);
    GPS_CHECK_EQ(salvaged("// gps:end includes\n", ""), all);
    GPS_CHECK_EQ(salvaged("helpers;\n", "a;\n// gps:end helpers\nb;\n"),
                 "includes;\n|work;\n|a;\nb;\n");
    GPS_CHECK_EQ(salvaged("// gps:frozen class\n", "// gps:frozen klass\n"),
                 all);
  }

  std::puts("-- a file made before the parts: one hole, all of it");
  {
    const std::string old = "// BEGIN GPS_PLUGIN_SPEC\nint x;";
    auto parts = std::get<std::vector<Part>>(gps::forge::AnyParts(old));
    GPS_CHECK(parts.size() == 1 && parts[0].name == gps::forge::kWholeFile);
    GPS_CHECK_EQ(gps::forge::TextOf(parts), old);
    GPS_CHECK(!gps::forge::SetHole(parts, "file", "int y;"));
    GPS_CHECK_EQ(gps::forge::TextOf(parts), std::string("int y;\n"));
    GPS_CHECK(gps::forge::AnyParts("// gps:frozen a\n").index() == 1);
  }

  std::puts("-- what is wrong, and where");
  GPS_CHECK(!gps::forge::HasParts("// BEGIN GPS_PLUGIN_SPEC\n"));
  GPS_CHECK_EQ(Problem("int x;\n// gps:frozen a\n// gps:end a\n"),
               "line 1: outside every part");
  GPS_CHECK_EQ(Problem("// gps:frozen a\n"), "part a has no end");
  GPS_CHECK_EQ(Problem("// gps:frozen a\n// gps:hole b\n"),
               "line 2: part a has no end before the next part");
  GPS_CHECK_EQ(Problem("// gps:frozen a\n// gps:end b\n"),
               "line 2: an end of b, which is not the open part");
  GPS_CHECK_EQ(Problem("// gps:frozen a\n// gps:end a\n// gps:frozen a\n// "
                       "gps:end a\n"),
               "line 3: a second part a");

  std::puts("-- every kind: its parts, three holes, each said");
  for (Archetype k :
       {Archetype::kVideoFilter, Archetype::kAudioFilter, Archetype::kTransform,
        Archetype::kSource, Archetype::kSink, Archetype::kGeneralElement}) {
    int holes = 0;
    for (const auto& p : gps::forge::PartsOf(k)) {
      holes += p.kind == PartKind::kHole ? 1 : 0;
      GPS_CHECK(!gps::forge::WhatOf(k, p.name).empty());
    }
    GPS_CHECK_EQ(holes, 3);
    GPS_CHECK(!gps::forge::CostOf(k).empty());
  }
  GPS_CHECK(gps::forge::WhatOf(Archetype::kSource, "work").find("EOS") !=
            std::string::npos);
  return gps::testing::Finish("parts_test");
}
