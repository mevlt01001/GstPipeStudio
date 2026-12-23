// parts.cc – see parts.h.
// SPDX-License-Identifier: MIT
#include "forge/parts/parts.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "forge/spec/spec.h"

namespace gps::forge {
namespace {

constexpr std::string_view kFrozen = "// gps:frozen ";
constexpr std::string_view kHole = "// gps:hole ";
constexpr std::string_view kEnd = "// gps:end ";

std::string_view Trimmed(std::string_view line) {
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r' ||
                           line.back() == ' ' || line.back() == '\t')) {
    line.remove_suffix(1);
  }
  while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
    line.remove_prefix(1);
  }
  return line;
}

bool Starts(std::string_view line, std::string_view with) {
  return line.substr(0, with.size()) == with;
}

bool IsMarker(std::string_view line) {
  return Starts(line, kFrozen) || Starts(line, kHole) || Starts(line, kEnd);
}

// The first marker line in a text, or nullopt.
std::optional<std::string> MarkerIn(const std::string& text) {
  std::size_t begin = 0;
  while (begin < text.size()) {
    const std::size_t end = std::min(text.find('\n', begin), text.size());
    const std::string_view line =
        Trimmed(std::string_view(text).substr(begin, end - begin));
    if (IsMarker(line)) return std::string(line);
    begin = end + 1;
  }
  return std::nullopt;
}

std::string Where(int line) { return "line " + std::to_string(line) + ": "; }

}  // namespace

std::vector<PartInfo> PartsOf(Archetype /*kind*/) {
  // Every kind has the same parts; a kind's own C++ fills them differently.
  return {
      {"head", PartKind::kFrozen},       {"includes", PartKind::kHole},
      {"class", PartKind::kFrozen},      {"identity", PartKind::kFrozen},
      {"pads", PartKind::kFrozen},       {"properties", PartKind::kFrozen},
      {"setup", PartKind::kFrozen},      {"machinery", PartKind::kFrozen},
      {"work.begin", PartKind::kFrozen}, {"work", PartKind::kHole},
      {"work.end", PartKind::kFrozen},   {"helpers", PartKind::kHole},
      {"values", PartKind::kFrozen},     {"register", PartKind::kFrozen},
  };
}

std::string_view WhatOf(Archetype kind, std::string_view part) {
  if (part == kWholeFile) {
    return "The whole C++ of the element. It was made before the studio wrote "
           "it in parts, so all of it is yours. What stands between BEGIN and "
           "END lines is written anew when the definition changes.";
  }
  if (part == "work") {
    switch (kind) {
      case Archetype::kVideoFilter:
        return "Your work: what happens to each video frame. You change its "
               "pixels in place; the frame then goes on downstream.";
      case Archetype::kAudioFilter:
        return "Your work: what happens to each block of audio samples, "
               "changed in place before it goes on.";
      case Archetype::kTransform:
        return "Your work: what becomes of each buffer that comes in. Push it "
               "(or a new one) to the output, or drop it.";
      case Archetype::kSource:
        return "Your work: how one buffer is made. Called again and again; "
               "return GST_FLOW_EOS when there is no more.";
      case Archetype::kSink:
        return "Your work: what is done with each buffer that arrives: shown, "
               "written, sent. Nothing goes on after it.";
      case Archetype::kGeneralElement:
      case Archetype::kAuto:
        return "Your work: what happens to a buffer arriving on an input, and "
               "which outputs it is pushed to.";
    }
  }
  if (part == "head") {
    return "The SDK's headers this element's own text uses. Written by the "
           "studio.";
  }
  if (part == "includes") {
    return "Your own #include lines, for the libraries your work uses (OpenCV, "
           "<cmath>, ...).";
  }
  if (part == "class") {
    return "The element's class: which kind of gps_elem element it is built "
           "on, how it is made, and the helpers the frozen parts call (reading "
           "caps). Follows the kind.";
  }
  if (part == "identity") {
    return "Who the element is: its long name, class, description, version, "
           "licence and author, as gst-inspect-1.0 shows them. Change them in "
           "the definition.";
  }
  if (part == "pads") {
    return "Its pads: each one's name, direction, when it exists (always, "
           "sometimes, on request) and the caps it takes. Change them in the "
           "definition.";
  }
  if (part == "properties") {
    return "Its properties: each one's name, type, range, default and when it "
           "may change. Change them in the definition.";
  }
  if (part == "setup") {
    return "What the definition decides when the element runs: live or not, "
           "clock sync, which input leads.";
  }
  if (part == "machinery") {
    return "The fixed machinery of this kind: caps negotiation, events "
           "(stream start, segment, end of stream) and threads. Every element "
           "of this kind needs it as it is.";
  }
  if (part == "work.begin") {
    return "The work's first line: what GStreamer hands your work.";
  }
  if (part == "work.end") return "The work's end.";
  if (part == "helpers") {
    return "Your own functions and fields, for the work to use.";
  }
  if (part == "values") {
    return "The properties' current values, as fields your work reads by "
           "name. Change them in the definition.";
  }
  if (part == "register") {
    return "How GStreamer finds the element: the plugin's entry point. Follows "
           "the identity.";
  }
  return "";
}

std::string_view CostOf(Archetype kind) {
  switch (kind) {
    case Archetype::kVideoFilter:
      return "One video input, one output: you change each frame's pixels. "
             "The easiest kind.";
    case Archetype::kAudioFilter:
      return "One audio input, one output: you change each block of samples.";
    case Archetype::kTransform:
      return "One input, one output, any caps: you turn each buffer into the "
             "one that goes out.";
    case Archetype::kSource:
      return "No input, one output: you make buffers (a camera, a file, a "
             "pattern).";
    case Archetype::kSink:
      return "One input, no output: you take each buffer out (show, write, "
             "send).";
    case Archetype::kGeneralElement:
      return "Any pads: queues, mailboxes, pads made on request. The most "
             "freedom, and the most to understand.";
    case Archetype::kAuto:
      return "Found from the pads: the simplest kind that has them.";
  }
  return "";
}

bool HasParts(const std::string& source) {
  std::size_t begin = 0;
  while (begin < source.size()) {
    const std::size_t end = std::min(source.find('\n', begin), source.size());
    const std::string_view line =
        Trimmed(std::string_view(source).substr(begin, end - begin));
    if (Starts(line, kFrozen) || Starts(line, kHole)) return true;
    begin = end + 1;
  }
  return false;
}

std::variant<std::vector<Part>, std::string> ReadParts(
    const std::string& source) {
  std::vector<Part> parts;
  bool inside = false;
  int number = 0;
  std::size_t begin = 0;
  while (begin < source.size()) {
    const std::size_t newline = source.find('\n', begin);
    const std::size_t end =
        newline == std::string::npos ? source.size() : newline + 1;
    const std::string_view raw =
        std::string_view(source).substr(begin, end - begin);
    const std::string_view line = Trimmed(raw);
    ++number;
    begin = end;
    const bool frozen = Starts(line, kFrozen), hole = Starts(line, kHole);
    if (frozen || hole) {
      if (inside) {
        return Where(number) + "part " + parts.back().name +
               " has no end before the next part";
      }
      Part p;
      p.name = std::string(line.substr((frozen ? kFrozen : kHole).size()));
      p.kind = frozen ? PartKind::kFrozen : PartKind::kHole;
      p.first_line = number + 1;
      if (Find(parts, p.name)) {
        return Where(number) + "a second part " + p.name;
      }
      parts.push_back(std::move(p));
      inside = true;
      continue;
    }
    if (Starts(line, kEnd)) {
      const std::string_view name = line.substr(kEnd.size());
      if (!inside || parts.back().name != name) {
        return Where(number) + "an end of " + std::string(name) +
               ", which is not the open part";
      }
      inside = false;
      continue;
    }
    if (inside) {
      parts.back().text.append(raw);
      if (raw.empty() || raw.back() != '\n') parts.back().text += '\n';
    } else if (!line.empty()) {
      return Where(number) + "outside every part";
    }
  }
  if (inside) return "part " + parts.back().name + " has no end";
  if (parts.empty()) return std::string("no parts");
  return parts;
}

std::vector<Part> SalvageParts(Archetype kind, const std::string& source) {
  std::vector<Part> parts;
  for (const PartInfo& info : PartsOf(kind)) {
    parts.push_back({std::string(info.name), info.kind, "", 0});
  }
  const auto at = [&parts](std::string_view name) {
    return std::find_if(parts.begin(), parts.end(),
                        [&](const Part& p) { return p.name == name; });
  };
  auto open = parts.end();  // the part the lines are in
  auto last = parts.end();  // the one before them, when they are in none
  std::string loose;        // what stands in none
  const auto keep = [&](std::vector<Part>::iterator part) {
    if (part != parts.end() && !Trimmed(loose).empty()) part->text += loose;
    loose.clear();
  };
  // No marker says where the loose text goes: the hole before it, or the one
  // that comes next.
  const auto place = [&] {
    auto to = last;
    if (to != parts.end() && to->kind != PartKind::kHole) ++to;
    keep(to != parts.end() && to->kind == PartKind::kHole ? to : parts.end());
  };
  std::size_t begin = 0;
  while (begin < source.size()) {
    const std::size_t newline = source.find('\n', begin);
    const std::size_t end =
        newline == std::string::npos ? source.size() : newline + 1;
    const std::string_view raw =
        std::string_view(source).substr(begin, end - begin);
    const std::string_view line = Trimmed(raw);
    begin = end;
    if (Starts(line, kFrozen) || Starts(line, kHole)) {
      place();
      open = at(line.substr((Starts(line, kFrozen) ? kFrozen : kHole).size()));
      if (open != parts.end()) last = open;
    } else if (Starts(line, kEnd)) {
      const auto ended = at(line.substr(kEnd.size()));
      if (open == parts.end()) {
        keep(ended);  // its begin marker is gone
        if (ended != parts.end()) last = ended;
      } else if (ended == open) {
        open = parts.end();
      }
    } else {
      std::string& to = open == parts.end() ? loose : open->text;
      to.append(raw);
      if (raw.back() != '\n') to += '\n';
    }
  }
  place();
  return parts;
}

std::string WriteParts(const std::vector<Part>& parts) {
  std::string out;
  for (const Part& p : parts) {
    out.append(p.kind == PartKind::kHole ? kHole : kFrozen)
        .append(p.name)
        .append("\n")
        .append(p.text)
        .append(kEnd)
        .append(p.name)
        .append("\n");
  }
  return out;
}

std::variant<std::vector<Part>, std::string> AnyParts(
    const std::string& source) {
  if (HasParts(source)) return ReadParts(source);
  return std::vector<Part>{
      {std::string(kWholeFile), PartKind::kHole, source, 1}};
}

std::string TextOf(const std::vector<Part>& parts) {
  return parts.size() == 1 && parts[0].name == kWholeFile ? parts[0].text
                                                          : WriteParts(parts);
}

std::optional<std::string> SetHole(std::vector<Part>& parts,
                                   std::string_view name, std::string text) {
  for (Part& p : parts) {
    if (p.name != name) continue;
    if (p.kind != PartKind::kHole) {
      return "the part " + p.name +
             " is frozen: the studio writes it from the definition";
    }
    if (const auto marker = MarkerIn(text)) {
      return "`" + *marker + "` cannot be written in " + p.name +
             ": such lines mark where the file's parts begin and end";
    }
    if (!text.empty() && text.back() != '\n') text += '\n';
    p.text = std::move(text);
    return std::nullopt;
  }
  return "there is no part " + std::string(name);
}

const Part* Find(const std::vector<Part>& parts, std::string_view name) {
  for (const Part& p : parts) {
    if (p.name == name) return &p;
  }
  return nullptr;
}

}  // namespace gps::forge
