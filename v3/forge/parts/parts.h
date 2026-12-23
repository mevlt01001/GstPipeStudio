// parts.h – a custom element's C++ file as named parts: the frozen ones the
// studio writes, the holes the author writes.
// Secret (C61): how a part is marked in the file (a line of its own,
// "// gps:frozen <name>", "// gps:hole <name>", "// gps:end <name>"), which
// parts each kind of element has and in which order, which are holes, and
// what each does, said for someone who has never made an element. The C++
// inside the parts is forge.codegen's.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_PARTS_PARTS_H_
#define GPS_V3_FORGE_PARTS_PARTS_H_

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {

enum class PartKind { kFrozen, kHole };

struct Part {
  std::string name;
  PartKind kind = PartKind::kFrozen;
  std::string text;    // the lines between its markers, each with its '\n'
  int first_line = 0;  // of text, counted from 1; its begin marker is above
};

// The kinds' parts, in the order a file has them.
struct PartInfo {
  std::string_view name;
  PartKind kind;
};
std::vector<PartInfo> PartsOf(Archetype kind);
// What a part does, for this kind; "" for a name the kind has not.
std::string_view WhatOf(Archetype kind, std::string_view part);
// What a kind asks of its author, in a sentence: to choose a kind with.
std::string_view CostOf(Archetype kind);

// True when the file is marked in parts (made since step 11a).
bool HasParts(const std::string& source);
// Every line in one part; blank lines between parts are dropped. The string
// says what is wrong and on which line.
std::variant<std::vector<Part>, std::string> ReadParts(
    const std::string& source);
std::string WriteParts(const std::vector<Part>& parts);
// Of any file: one that is not marked (made before step 11a) is one hole, all
// of it, called kWholeFile. TextOf is the other way.
inline constexpr std::string_view kWholeFile = "file";
std::variant<std::vector<Part>, std::string> AnyParts(
    const std::string& source);
std::string TextOf(const std::vector<Part>& parts);
// The part of this name, or nullptr.
const Part* Find(const std::vector<Part>& parts, std::string_view name);
// A file whose marker lines were broken by hand, read as well as it can be: the
// kind's parts, all of them, the holes with their text (what stands outside
// every part goes to the hole it stood in); a frozen part may be empty.
std::vector<Part> SalvageParts(Archetype kind, const std::string& source);
// A hole's new text (a last newline added); the answer says why not: no such
// part, a frozen one, or a marker line in the text.
std::optional<std::string> SetHole(std::vector<Part>& parts,
                                   std::string_view name, std::string text);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_PARTS_PARTS_H_
