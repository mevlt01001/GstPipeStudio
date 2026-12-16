// codegen.cc – see codegen.h. The text is v2 studio/plugins/scaffold's, byte
// for byte.
// SPDX-License-Identifier: MIT
#include "forge/codegen/codegen.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "forge/codegen/archetype.h"
#include "forge/codegen/literal.h"
#include "forge/spec/spec.h"

namespace gps::forge {
namespace {

using codegen::ArchetypeCode;
using codegen::Boolean;
using codegen::Quoted;

const ArchetypeCode& CodeOf(const Spec& spec) {
  switch (Resolved(spec)) {
    case Archetype::kVideoFilter:
      return codegen::kVideoFilter;
    case Archetype::kAudioFilter:
      return codegen::kAudioFilter;
    case Archetype::kTransform:
      return codegen::kTransform;
    case Archetype::kSource:
      return codegen::kSource;
    case Archetype::kSink:
      return codegen::kSink;
    case Archetype::kGeneralElement:
    case Archetype::kAuto:
      break;
  }
  return codegen::kGeneral;
}

std::string Joined(const std::vector<std::string>& parts, const char* between) {
  std::string out;
  for (const std::string& part : parts) {
    out += (out.empty() ? "" : between) + part;
  }
  return out;
}

// ---- what the definition owns

std::string Member(const Property& p) {
  std::string name = p.name;
  std::replace(name.begin(), name.end(), '-', '_');
  return "prop_" + name + "_";
}

std::string PortLine(const Port& p) {
  const std::string same = Quoted(p.name) + ", " + codegen::Caps(p) +
                           ", Presence::" + NameOf(p.presence);
  if (p.direction == Direction::kSrc) {
    return "        b.addSrcPort(" + same + ");\n";
  }
  return "        b.addSinkPort(" + same + ", InputMode::" + NameOf(p.input) +
         ", " + std::to_string(p.queue_capacity) +
         ", OverflowPolicy::" + NameOf(p.overflow) + ");\n";
}

std::string PropertyLines(const Property& p) {
  return "        b.properties.prop(" + Quoted(p.name) +
         ", &CustomElement::" + Member(p) + ", " +
         Joined(codegen::ValuesOf(p), ", ") +
         ")\n"
         "            .nick(" +
         Quoted(p.nick.empty() ? p.name : p.nick) + ").blurb(" +
         Quoted(p.blurb) +
         ")\n"
         "            .mutability(Mutability::" +
         NameOf(p.mutability) + ").controllable(" + Boolean(p.controllable) +
         ");\n";
}

std::string Description(const Spec& spec) {
  std::string text =
      "    static constexpr const char* pluginDescription = " +
      Quoted(spec.description.empty() ? spec.long_name : spec.description) +
      ";\n"
      "    static constexpr const char* pluginVersion = " +
      Quoted(spec.version) +
      ";\n"
      "    static constexpr const char* pluginLicense = " +
      Quoted(spec.license) +
      ";\n\n"
      "    static void describe(ElementClassBuilder& b) {\n"
      "        b.setMetadata(" +
      Quoted(spec.long_name) + ", " + Quoted(Category(spec)) +
      ", pluginDescription, " + Quoted(spec.author) + ");\n";
  for (const Port& p : spec.ports) text += PortLine(p);
  for (const Property& p : spec.properties) text += PropertyLines(p);
  if (!spec.uri_protocol.empty()) {
    text += "        b.enableUriHandler(GST_URI_SRC, {" +
            Quoted(spec.uri_protocol) + "});\n";
  }
  return text + "    }\n" + CodeOf(spec).options(spec);
}

std::string Members(const Spec& spec) {
  std::string text;
  for (const Property& p : spec.properties) {
    text += std::string("    ") + codegen::TypeOf(p) + " " + Member(p) + " = " +
            codegen::ValuesOf(p).front() + ";\n";
  }
  return text;
}

std::string Dependencies(const Spec& spec) {
  std::string out;
  for (const std::string& name : spec.extra_find_packages) {
    const std::string target = name + "::" + name;
    out += "find_package(" + name +
           " REQUIRED)\n"
           "if(TARGET " +
           target + ")\n    target_link_libraries(custom_plugin PRIVATE " +
           target + ")\nendif()\n";
  }
  if (!spec.extra_pkg_config.empty()) {
    out +=
        "pkg_check_modules(PLUGIN_DEPS REQUIRED IMPORTED_TARGET " +
        Joined(spec.extra_pkg_config, " ") +
        ")\n"
        "target_link_libraries(custom_plugin PRIVATE PkgConfig::PLUGIN_DEPS)\n";
  }
  return out;
}

// ---- marked regions

struct Region {
  std::string prefix, marker;  // the comment sign, the name
  std::string (*body)(const Spec&);

  std::string Line(const char* word) const {
    return prefix + " " + word + " " + marker;
  }
  std::string Whole(const Spec& spec) const {
    return Line("BEGIN") + "\n" + body(spec) + Line("END") + "\n";
  }
};
const Region kDescription{"//", "GPS_PLUGIN_SPEC", Description};
const Region kMembers{"//", "GPS_PLUGIN_PROPERTIES", Members};
const Region kDependencies{"#", "GPS_PLUGIN_DEPENDENCIES", Dependencies};

struct Line {
  size_t begin, end;  // end: its newline, or the end of the text
};
// The lines that say exactly this; a '\r' at the end is the file's way of
// ending lines.
std::vector<Line> LinesSaying(const std::string& said,
                              const std::string& text) {
  std::vector<Line> out;
  for (size_t begin = 0; begin <= text.size();) {
    const size_t end = std::min(text.find('\n', begin), text.size());
    std::string line = text.substr(begin, end - begin);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == said) out.push_back({begin, end});
    begin = end + 1;
  }
  return out;
}

// Puts the region's new body into text; the answer says why it could not.
std::optional<std::string> Renew(const Region& region, const Spec& spec,
                                 std::string& text) {
  const auto begins = LinesSaying(region.Line("BEGIN"), text),
             ends = LinesSaying(region.Line("END"), text);
  if (begins.empty() || ends.empty()) {
    return "Restore the " + region.marker +
           " markers before editing the specification.";
  }
  if (begins.size() > 1 || ends.size() > 1 || begins[0].begin > ends[0].begin) {
    return "Use exactly one ordered pair of " + region.marker + " markers.";
  }
  std::string body = region.body(spec);
  const size_t from = begins[0].end + 1;
  if (text[begins[0].end - 1] == '\r') {
    for (size_t at = 0; (at = body.find('\n', at)) != std::string::npos;
         at += 2) {
      body.insert(at, "\r");
    }
  }
  text.replace(from, ends[0].begin - from, body);
  return std::nullopt;
}

// ---- the files

const char* const kHead = R"cpp(#include "gps_elem/archetypes.h"
#include "gps_elem/barrier.h"
#include "gps_elem/register.h"

#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {
using namespace gps::elem;

Caps readCaps(const std::string& text) {
    auto caps = Caps::fromString(text);
    if (!caps.isValid() || caps.isEmpty()) throw std::invalid_argument("Invalid caps: " + text);
    return caps;
}

[[maybe_unused]] Buffer textBuffer(const std::string& text) {
    auto buffer = Buffer::allocate(text.size());
    auto map = buffer.write();
    if (map.valid()) std::memcpy(map.data(), text.data(), text.size());
    return buffer;
}

)cpp";

std::string SourceOf(const Spec& spec) {
  const ArchetypeCode& code = CodeOf(spec);
  const std::string base = code.base;
  return kHead +
         ("class CustomElement final : public " + base +
          " {\npublic:\n"
          "    explicit CustomElement(GstElement* raw) : " +
          base + "(raw) { configure(); }\n\n") +
         kDescription.Whole(spec) + "\nprivate:\n" + code.starter + "\n" +
         kMembers.Whole(spec) +
         "};\n}  // namespace\n\nGPS_ELEM_DEFINE_PLUGIN(" + spec.id +
         ", CustomElement::pluginDescription, CustomElement::pluginVersion, "
         "CustomElement::pluginLicense,\n"
         "    \"GstPipeStudio\", "
         "\"https://github.com/mevlt01001/GstPipeStudio\", {\n"
         "    return registerElement<CustomElement>(plugin, " +
         Quoted(spec.id) + ");\n})\n";
}

std::string CmakeOf(const Spec& spec) {
  return "cmake_minimum_required(VERSION 3.16)\n"
         "project(" +
         spec.id +
         " LANGUAGES CXX)\n"
         "find_package(" +
         kSdkPackage +
         " CONFIG REQUIRED)\n"
         "add_library(custom_plugin MODULE " +
         SourceFile(spec.id) +
         ")\n"
         "set_target_properties(custom_plugin PROPERTIES OUTPUT_NAME " +
         ModuleName(spec.id) +
         " CXX_EXTENSIONS OFF)\n"
         "target_compile_features(custom_plugin PRIVATE cxx_std_17)\n"
         "target_compile_options(custom_plugin PRIVATE -Wall -Wextra)\n"
         "target_link_options(custom_plugin PRIVATE -Wl,--no-undefined)\n"
         "target_link_libraries(custom_plugin PRIVATE " +
         kSdkPackage + "::Plugin)\n\n" + kDependencies.Whole(spec);
}

}  // namespace

Files Generate(const Spec& spec) { return {SourceOf(spec), CmakeOf(spec)}; }

const std::vector<std::string>& PkgConfigPackages() {
  static const std::vector<std::string> kPackages{
      "gstreamer-1.0", "gstreamer-base-1.0", "gstreamer-video-1.0",
      "gstreamer-audio-1.0", "gstreamer-allocators-1.0"};
  return kPackages;
}

std::variant<Files, std::string> Regenerate(const Spec& spec,
                                            const Files& now) {
  Files next = now;
  if (auto why = Renew(kDescription, spec, next.source)) return *why;
  if (auto why = Renew(kMembers, spec, next.source)) return *why;
  if (auto why = Renew(kDependencies, spec, next.cmake)) return *why;
  return next;
}

}  // namespace gps::forge
