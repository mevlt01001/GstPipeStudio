// workshop.cc – see workshop.h.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "forge/blocks/blocks.h"
#include "forge/codegen/codegen.h"
#include "forge/parts/parts.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/way/way.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"
#include "wire/wire.h"

namespace gps::forge {
namespace {

std::string FailureOf(os::BuildResult::End end) {
  switch (end) {
    case os::BuildResult::End::kOk:
      return "";
    case os::BuildResult::End::kMissingTool:
      return std::string(
                 "Custom plugins need CMake, a C++ compiler and "
                 "pkg-config.\n") +
             os::kInstallTools;
    case os::BuildResult::End::kMissingPackages:
      return std::string("The GStreamer development packages are missing.\n") +
             os::kInstallTools;
    case os::BuildResult::End::kConfigureFailed:
      return "CMake configuration failed.";
    case os::BuildResult::End::kCompileFailed:
      return "Plugin compilation failed.";
    case os::BuildResult::End::kStopped:
      return "The build was stopped.";
  }
  return "";
}

const char* const kNoSource = "This plugin has no buildable source.";

// What is known of a factory whose source is not: its definition is only shown.
Spec SpecOf(const model::FactoryEntry& factory) {
  Spec spec;
  spec.id = factory.factory;
  spec.long_name =
      factory.long_name.empty() ? factory.factory : factory.long_name;
  spec.klass = factory.klass;
  spec.archetype = Archetype::kGeneralElement;
  auto add = [&](const char* name, Direction direction) {
    Port port;
    port.name = name;
    port.direction = direction;
    port.caps = Caps::kAny;
    spec.ports.push_back(port);
  };
  if (!factory.is_source) add("sink", Direction::kSink);
  if (!factory.is_sink) add("src", Direction::kSrc);
  return spec;
}

std::vector<wire::ScriptProblem> WireProblems(
    const std::vector<ScriptProblem>& problems) {
  std::vector<wire::ScriptProblem> out;
  for (const ScriptProblem& p : problems) {
    out.push_back({p.line, p.column, p.severity, p.message, p.fix});
  }
  return out;
}

std::string FirstError(const std::vector<ScriptProblem>& problems) {
  for (const ScriptProblem& p : problems) {
    if (p.severity == "error") {
      return "line " + std::to_string(p.line) + ": " + p.message;
    }
  }
  return "";
}

std::string Trimmed(std::string_view text) {
  const size_t from = text.find_first_not_of(" \t");
  if (from == std::string_view::npos) return "";
  const size_t to = text.find_last_not_of(" \t\r");
  return std::string(text.substr(from, to - from + 1));
}

// The hole's text with these lines at its end, those not there already.
std::string WithLines(const Part* hole, const std::vector<std::string>& lines) {
  std::string text = hole ? hole->text : "";
  for (const std::string& line : lines) {
    bool there = false;
    size_t from = 0;
    while (from < text.size()) {
      size_t end = text.find('\n', from);
      if (end == std::string::npos) end = text.size();
      there = there || Trimmed(std::string_view(text).substr(
                           from, end - from)) == Trimmed(line);
      from = end + 1;
    }
    if (!there) text += line + "\n";
  }
  return text;
}

// The work hole made from the script, and what it needs added to the includes
// and helpers holes (never taken away); the answer says why it cannot be.
std::optional<std::string> WriteScript(std::vector<Part>& parts,
                                       const std::string& script,
                                       const CompiledScript& compiled) {
  if (auto why = SetHole(parts, "work", HoleWith(script, compiled.cpp))) {
    return why;
  }
  std::vector<std::string> includes;
  for (const std::string& header : compiled.includes) {
    includes.push_back("#include " + header);
  }
  if (auto why = SetHole(parts, "includes",
                         WithLines(Find(parts, "includes"), includes))) {
    return why;
  }
  if (compiled.helpers.empty()) return std::nullopt;
  return SetHole(parts, "helpers",
                 WithLines(Find(parts, "helpers"), compiled.helpers));
}

// A file in parts whose script-written work hole is made again for this
// definition; the answer says why it could not be.
std::optional<std::string> Rescript(const Spec& spec, std::string& source) {
  if (!HasParts(source)) return std::nullopt;
  auto read = ReadParts(source);
  auto* parts = std::get_if<std::vector<Part>>(&read);
  if (parts == nullptr) return std::nullopt;
  const Part* work = Find(*parts, "work");
  const auto script = work ? ScriptIn(work->text) : std::nullopt;
  if (!script) return std::nullopt;
  const CompiledScript compiled = CompileScript(spec, *script);
  if (!compiled.Ok()) {
    return "The script in the work hole does not fit this definition: " +
           FirstError(compiled.problems) + ".";
  }
  if (auto why = WriteScript(*parts, *script, compiled)) return why;
  source = WriteParts(*parts);
  return std::nullopt;
}

size_t LineCount(const std::string& text) {
  return static_cast<size_t>(std::count(text.begin(), text.end(), '\n'));
}

// The compiler's diagnostics, each placed in the element: its part and, in a
// hole written from a script, the script's line.
std::vector<wire::ElementDiagnostic> Located(
    const Spec& spec, const std::string& path, const std::string& text,
    const std::vector<os::Diagnostic>& found) {
  const auto read = HasParts(text)
                        ? ReadParts(text)
                        : std::variant<std::vector<Part>, std::string>(
                              std::string("no parts"));
  const auto* parts = std::get_if<std::vector<Part>>(&read);
  std::vector<wire::ElementDiagnostic> out;
  for (const os::Diagnostic& d : found) {
    wire::ElementDiagnostic e{d.file,    d.line, d.column, d.severity,
                              d.message, "",     0};
    if (parts != nullptr && d.file == path) {
      for (const Part& p : *parts) {
        const int last = p.first_line + static_cast<int>(LineCount(p.text)) - 1;
        if (d.line < p.first_line || d.line > last) continue;
        e.part = p.name;
        if (p.kind == PartKind::kHole) {
          e.script_line = ScriptLineOf(spec, p.text, d.line - p.first_line + 1);
        }
      }
    }
    out.push_back(std::move(e));
  }
  return out;
}
}  // namespace

std::variant<Entry, std::string> Workshop::entry(const std::string& id) const {
  if (auto found = store_.Find(id)) return std::move(*found);
  return "There is no plugin " + id + ".";
}

std::optional<std::string> Workshop::Taken(
    const std::vector<std::string>& ids) {
  const auto known = catalog_.Factories();
  if (known.empty()) return "GStreamer's elements could not be listed.";
  for (const std::string& id : ids) {
    if (std::any_of(
            known.begin(), known.end(),
            [&](const model::FactoryEntry& f) { return f.factory == id; })) {
      return "The factory ID " + id + " is already in use.";
    }
  }
  return std::nullopt;
}

std::variant<Entry, std::string> Workshop::Create(const Spec& spec) {
  if (auto why = Problem(spec)) return *why;
  if (auto why = Taken({spec.id})) return *why;
  const Files files = Generate(spec);
  if (auto why = store_.Add(spec, {{SourceFile(spec.id), files.source},
                                   {kCMakeFile, files.cmake}})) {
    return *why;
  }
  return entry(spec.id);
}

std::variant<Entry, std::string> Workshop::Begin(const std::string& id,
                                                 const std::string& long_name,
                                                 Archetype kind) {
  const Spec spec = Starter(id, long_name, kind);
  auto made = Create(spec);
  const std::string script = StarterScript(spec);
  if (std::holds_alternative<std::string>(made) || script.empty()) return made;
  const wire::ElementScript written = SetScript(id, script);
  if (written.status != "ok") return written.message;
  return made;
}

std::variant<Entry, std::string> Workshop::Update(const std::string& id,
                                                  const Spec& spec) {
  const auto now = entry(id);
  if (auto* why = std::get_if<std::string>(&now)) return *why;
  const Entry& old = std::get<Entry>(now);
  if (old.binary_only) {
    return std::string("This plugin has no editable specification.");
  }
  if (auto why = Problem(spec)) return *why;
  if (spec.id != id || Resolved(spec) != Resolved(old.spec)) {
    return std::string(
        "The factory ID and resolved C++ base class are fixed after creation.");
  }
  const auto source = store_.Text(id, SourceFile(id)),
             cmake = store_.Text(id, kCMakeFile);
  if (!source || !cmake) {
    return "cannot read " + old.folder + "/" +
           (source ? kCMakeFile : SourceFile(id));
  }
  const auto next = Regenerate(spec, {*source, *cmake});
  if (auto* why = std::get_if<std::string>(&next)) return *why;
  Files files = std::get<Files>(next);
  if (auto why = Rescript(spec, files.source)) return *why;
  if (auto why = store_.Replace(
          spec, {{SourceFile(id), files.source}, {kCMakeFile, files.cmake}})) {
    return *why;
  }
  return entry(id);
}

std::variant<Source, std::string> Workshop::source(
    const std::string& id) const {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return *why;
  const Entry& element = std::get<Entry>(found);
  if (element.binary_only) {
    return std::string("This plugin has no editable source.");
  }
  auto text = store_.Text(id, SourceFile(id));
  if (!text) return "cannot read " + element.source;
  return Source{element.source, std::move(*text)};
}

std::variant<Entry, std::string> Workshop::SetSource(const std::string& id,
                                                     const std::string& text) {
  const auto now = source(id);
  if (auto* why = std::get_if<std::string>(&now)) return *why;
  if (HasParts(std::get<Source>(now).text)) {
    const auto read = ReadParts(text);
    if (const auto* why = std::get_if<std::string>(&read)) {
      return "The file is in parts, and the new text is not: " + *why + ".";
    }
    const auto found = entry(id);
    const auto changed = ChangedFrozen(std::get<Entry>(found).spec, text);
    if (!changed.empty()) {
      std::string names;
      for (const std::string& n : changed) {
        names += (names.empty() ? "" : ", ") + n;
      }
      return "Frozen parts changed (" + names +
             "): the studio writes them from the definition. Write in the "
             "holes, or change the definition.";
    }
  }
  if (auto why = store_.SetText(id, SourceFile(id), text)) return *why;
  return entry(id);
}

std::variant<std::vector<Part>, std::string> Workshop::Parts(
    const std::string& id) const {
  const auto now = source(id);
  if (auto* why = std::get_if<std::string>(&now)) return *why;
  return AnyParts(std::get<Source>(now).text);
}

std::variant<Entry, std::string> Workshop::SetHole(const std::string& id,
                                                   const std::string& hole,
                                                   const std::string& text) {
  auto parts = Parts(id);
  if (auto* why = std::get_if<std::string>(&parts)) return *why;
  auto& list = std::get<std::vector<Part>>(parts);
  if (auto why = forge::SetHole(list, hole, text)) return *why;
  if (auto why = store_.SetText(id, SourceFile(id), TextOf(list))) {
    return *why;
  }
  return entry(id);
}

wire::ElementParts Workshop::PartsOf(const std::string& id) const {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) {
    return PartsReply(Spec{}, *why, {});
  }
  const Spec& spec = std::get<Entry>(found).spec;
  const auto parts = Parts(id);
  if (parts.index() != 0) return PartsReply(spec, parts, {});
  const auto now = source(id);
  const std::string& text = std::get<Source>(now).text;
  std::vector<std::string> changed;
  if (HasParts(text)) changed = ChangedFrozen(spec, text);
  wire::ElementParts reply = PartsReply(spec, parts, {});
  const Part* work = Find(std::get<std::vector<Part>>(parts), "work");
  if (const auto script = work ? ScriptIn(work->text) : std::nullopt) {
    const CompiledScript compiled = CompileScript(spec, *script);
    reply.problems = WireProblems(compiled.problems);
    if (compiled.Ok() && work->text != HoleWith(*script, compiled.cpp)) {
      changed.emplace_back("work");
    }
  }
  reply.changed = std::move(changed);
  return reply;
}

wire::ElementScript Workshop::Script(const std::string& id) const {
  wire::ElementScript reply;
  reply.id = id;
  reply.hole = "work";
  const auto found = entry(id);
  const auto parts = Parts(id);
  if (const auto* why = std::get_if<std::string>(&parts)) {
    reply.status = "error";
    reply.message = *why;
    return reply;
  }
  reply.status = "ok";
  const Part* work = Find(std::get<std::vector<Part>>(parts), "work");
  if (work == nullptr) reply.hole = kWholeFile;  // an older file
  const auto script = work ? ScriptIn(work->text) : std::nullopt;
  reply.language = script ? "script" : "cpp";
  if (script) {
    reply.script = *script;
    reply.problems = WireProblems(
        CompileScript(std::get<Entry>(found).spec, *script).problems);
  }
  return reply;
}

wire::ElementBlocks Workshop::Blocks(const std::string& id) const {
  const wire::ElementScript script = Script(id);
  wire::ElementBlocks reply;
  reply.status = script.status;
  reply.message = script.message;
  reply.id = id;
  reply.hole = script.hole;
  reply.language = script.language;
  reply.problems = script.problems;
  const auto found = entry(id);
  if (const Entry* e = std::get_if<Entry>(&found)) {
    reply.palette.json = PaletteOf(e->spec, script.script);
    if (script.language == "script") {
      reply.blocks.json = BlocksOf(e->spec, script.script).json;
    }
  }
  return reply;
}

wire::ElementWay Workshop::Way(const std::string& id) const {
  const wire::ElementScript script = Script(id);
  wire::ElementWay reply;
  reply.status = script.status;
  reply.message = script.message;
  reply.id = id;
  const auto found = entry(id);
  if (const Entry* e = std::get_if<Entry>(&found);
      e != nullptr && script.status == "ok") {
    for (const WayStep& s : WayOf(e->spec, script.script)) {
      reply.steps.push_back({s.title, s.about, s.line, s.depth});
    }
  }
  return reply;
}

wire::ElementBlocks Workshop::SetBlocks(const std::string& id,
                                        const std::string& json) {
  const BlocksScript script = ScriptOf(json);
  if (!script.why.empty()) {
    wire::ElementBlocks reply = Blocks(id);
    reply.status = "error";
    reply.message = "The blocks are not a script: " + script.why;
    return reply;
  }
  const wire::ElementScript written = SetScript(id, script.script);
  wire::ElementBlocks reply = Blocks(id);
  if (written.status != "ok") {
    reply.status = written.status;
    reply.message = written.message;
    reply.problems = written.problems;
  }
  return reply;
}

wire::ElementScript Workshop::SetScript(const std::string& id,
                                        const std::string& script) {
  wire::ElementScript reply;
  reply.id = id;
  reply.hole = "work";
  reply.script = script;
  reply.language = "script";
  auto fail = [&](const std::string& why) {
    reply.status = "error";
    reply.message = why;
    return reply;
  };
  const auto found = entry(id);
  auto parts = Parts(id);
  if (const auto* why = std::get_if<std::string>(&parts)) return fail(*why);
  const CompiledScript compiled =
      CompileScript(std::get<Entry>(found).spec, script);
  reply.problems = WireProblems(compiled.problems);
  if (!compiled.Ok()) {
    return fail("The script has errors; nothing was written: " +
                FirstError(compiled.problems) + ".");
  }
  auto& list = std::get<std::vector<Part>>(parts);
  if (Find(list, "work") == nullptr) {
    return fail(
        "This element was made before the studio had blocks and scripts: its "
        "work is C++ only. Make a new element for them.");
  }
  if (auto why = WriteScript(list, script, compiled)) return fail(*why);
  if (auto why = store_.SetText(id, SourceFile(id), WriteParts(list))) {
    return fail(*why);
  }
  reply.status = "ok";
  return reply;
}

std::variant<Entry, std::string> Workshop::Restore(const std::string& id) {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return *why;
  const Spec& spec = std::get<Entry>(found).spec;
  const auto text = store_.Text(id, SourceFile(id));
  if (!text || !HasParts(*text)) return Update(id, spec);
  const auto read = ReadParts(*text);
  const auto* parts = std::get_if<std::vector<Part>>(&read);
  bool whole = parts != nullptr;
  for (const PartInfo& info : forge::PartsOf(Resolved(spec))) {
    whole = whole && Find(*parts, info.name) != nullptr;
  }
  if (whole) return Update(id, spec);
  // Marker lines were changed by hand: what stood in the holes is kept, and
  // the file as it was beside it.
  if (auto why = store_.SetText(id, SourceFile(id) + ".broken", *text)) {
    return *why;
  }
  if (auto why =
          store_.SetText(id, SourceFile(id),
                         WriteParts(SalvageParts(Resolved(spec), *text)))) {
    return *why;
  }
  auto restored = Update(id, spec);
  if (restored.index() != 0) (void)store_.SetText(id, SourceFile(id), *text);
  return restored;
}

std::optional<std::string> Workshop::Verify(const std::string& id,
                                            const std::string& module) {
  const auto loaded = catalog_.PluginFile(module);
  if (auto* why = std::get_if<std::string>(&loaded)) return *why;
  const auto& made = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::any_of(made.begin(), made.end(), [&](const model::FactoryEntry& f) {
        return f.factory == id;
      })) {
    return std::nullopt;
  }
  return "The module did not register the expected factory " + id + ".";
}

wire::ElementReply Workshop::Analyze(const std::string& id,
                                     const std::optional<std::string>& text,
                                     const std::function<bool()>& stop) {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return Failure(*why);
  const Entry& element = std::get<Entry>(found);
  if (element.binary_only) return Failure(kNoSource);
  const std::string package = options_.sdk + "/cmake";
  if (!os::Exists(package + "/" + kSdkPackage + "Config.cmake")) {
    return Failure(std::string(kSdkPackage) +
                   "Config.cmake was not found. Reinstall GstPipeStudio or set "
                   "GPS_ELEMENT_SDK_DIR to the SDK directory.");
  }
  const std::string written =
      text ? *text : store_.Text(id, SourceFile(id)).value_or("");
  const os::BuildResult checked =
      os::CheckSyntax({element.folder,
                       store_.BuildFolder(id),
                       {{std::string(kSdkPackage) + "_DIR", package}},
                       PkgConfigPackages()},
                      element.source, written, stop);
  wire::ElementReply reply;
  reply.id = id;
  reply.source = element.source;
  reply.diagnostics =
      Located(element.spec, element.source, written, checked.diagnostics);
  const std::string why = FailureOf(checked.end) + os::Unexplained(checked);
  reply.status = why.empty() ? "ok" : "error";
  reply.message = why;
  return reply;
}

BuildReport Workshop::Build(const std::string& id,
                            const std::function<void(const std::string&)>& line,
                            const std::function<bool()>& stop) {
  BuildReport report;
  auto failed = [&](const std::string& why) {
    report.message = why;
    return report;
  };
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return failed(*why);
  const Entry& element = std::get<Entry>(found);
  if (element.binary_only) return failed(kNoSource);
  const std::string package = options_.sdk + "/cmake";
  if (!os::Exists(package + "/" + kSdkPackage + "Config.cmake")) {
    return failed(std::string(kSdkPackage) +
                  "Config.cmake was not found. Reinstall GstPipeStudio or set "
                  "GPS_ELEMENT_SDK_DIR to the SDK directory.");
  }

  const std::string sources = store_.Fingerprint(id);
  if (sources.empty()) {
    return failed("cannot read the files in " + element.folder);
  }
  // From here on nothing is verified: a build that is cut short leaves a module
  // that cannot be installed.
  if (auto why = store_.Record(id, {})) return failed(*why);

  const auto made = os::Build({element.folder,
                               store_.BuildFolder(id),
                               {{std::string(kSdkPackage) + "_DIR", package}},
                               PkgConfigPackages()},
                              line, stop);
  report.diagnostics =
      Located(element.spec, element.source,
              store_.Text(id, SourceFile(id)).value_or(""), made.diagnostics);
  std::string why = FailureOf(made.end) + os::Unexplained(made);
  if (made.end == os::BuildResult::End::kStopped) return failed(why);
  const std::string module = store_.ModuleHash(
      id);  // before it is loaded: what is verified is what may be installed
  if (why.empty()) why = Verify(id, store_.BuiltModule(id)).value_or("");
  if (store_.Fingerprint(id) != sources) {
    why =
        "Plugin files changed during the build. Build again to install the "
        "latest source.";
  }
  const bool ok = why.empty();
  if (auto unwritten = store_.Record(
          id, {ok ? sources : "", ok ? module : "", why, made.output})) {
    return failed(*unwritten);
  }
  if (!ok) return failed(why);
  report.ok = true;
  report.module = store_.BuiltModule(id);
  if (line) line("Verified GStreamer factory " + id);
  return report;
}

std::variant<Installation, std::string> Workshop::Install(
    const std::string& id) {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return *why;
  const Entry& element = std::get<Entry>(found);
  if (element.binary_only) return std::string(kNoSource);
  if (auto why = store_.Publish(id)) return *why;
  catalog_.Refresh();
  if (std::holds_alternative<std::string>(catalog_.Factory(id))) {
    return std::string(
        "The factory was verified but could not be refreshed in the active "
        "GStreamer registry.");
  }
  return Installation{Binaries(options_.root) + "/" + element.module, {id}};
}

std::variant<Entry, std::string> Workshop::ImportFolder(
    const std::string& folder) {
  const auto read = store_.DefinitionIn(folder);
  if (auto* why = std::get_if<std::string>(&read)) return *why;
  const Spec& spec = std::get<Spec>(read);
  if (auto why = Taken({spec.id})) return *why;
  if (auto why = store_.AddFolder(spec, folder)) return *why;
  return entry(spec.id);
}

std::variant<Installation, std::string> Workshop::ImportModule(
    const std::string& file) {
  if (auto why = store_.ModuleProblem(file)) {
    return *why;  // before it is loaded
  }
  const auto loaded = catalog_.PluginFile(file);
  if (auto* why = std::get_if<std::string>(&loaded)) return *why;
  std::vector<Spec> specs;
  Installation made{
      Binaries(options_.root) + file.substr(file.find_last_of('/')), {}};
  for (const model::FactoryEntry& factory :
       std::get<std::vector<model::FactoryEntry>>(loaded)) {
    specs.push_back(SpecOf(factory));
    if (auto why = Problem(specs.back())) return *why;
    made.factories.push_back(factory.factory);
  }
  if (specs.empty()) {
    return std::string("GStreamer could not verify the plugin module.");
  }
  if (auto why = Taken(made.factories)) return *why;
  if (auto why = store_.AddModule(specs, file)) return *why;
  catalog_.Refresh();
  std::string unseen;
  for (const std::string& id : made.factories) {
    if (std::holds_alternative<std::string>(catalog_.Factory(id))) {
      unseen += (unseen.empty() ? "" : ", ") + id;
    }
  }
  if (!unseen.empty()) return "Unable to refresh imported factories: " + unseen;
  return made;
}

// ---- the answers

wire::ElementReply Failure(const std::string& why) {
  wire::ElementReply reply;
  reply.status = "error";
  reply.message = why;
  return reply;
}

wire::ElementParts PartsReply(
    const Spec& spec, const std::variant<std::vector<Part>, std::string>& parts,
    const std::vector<std::string>& changed) {
  wire::ElementParts reply;
  reply.id = spec.id;
  reply.kind = NameOf(Resolved(spec));
  if (const auto* why = std::get_if<std::string>(&parts)) {
    reply.status = "error";
    reply.message = *why;
    return reply;
  }
  reply.status = "ok";
  for (const Part& p : std::get<std::vector<Part>>(parts)) {
    reply.parts.push_back(
        {p.name, p.kind == PartKind::kHole ? "hole" : "frozen",
         std::string(WhatOf(Resolved(spec), p.name)), p.first_line, p.text});
  }
  reply.changed = changed;
  return reply;
}

wire::ElementReply ReplyTo(const std::variant<Entry, std::string>& answer) {
  if (auto* why = std::get_if<std::string>(&answer)) return Failure(*why);
  const Entry& entry = std::get<Entry>(answer);
  wire::ElementReply reply;
  reply.status = "ok";
  reply.id = entry.spec.id;
  reply.folder = entry.folder;
  reply.source = entry.source;
  return reply;
}

wire::ElementReply ReplyTo(
    const std::variant<Installation, std::string>& answer,
    const std::string& id) {
  if (auto* why = std::get_if<std::string>(&answer)) return Failure(*why);
  wire::ElementReply reply;
  reply.status = "ok";
  reply.id = id;
  reply.module = std::get<Installation>(answer).module;
  reply.factories = std::get<Installation>(answer).factories;
  return reply;
}

wire::ElementReply ReplyTo(const BuildReport& report, const std::string& id) {
  wire::ElementReply reply;
  reply.status = report.ok ? "ok" : "error";
  reply.message = report.message;
  reply.id = id;
  reply.module = report.module;
  reply.diagnostics = report.diagnostics;
  return reply;
}

wire::ElementList ListOf(const std::vector<Entry>& entries) {
  wire::ElementList list;
  for (const Entry& e : entries) {
    list.plugins.push_back({e.spec.id, e.spec.long_name, Name(e.state),
                            Name(e.installed), e.binary_only, e.folder,
                            e.source, e.error});
  }
  return list;
}

std::optional<std::string> Workshop::Remove(const std::string& id,
                                            const std::string& trash) {
  if (auto why = store_.Remove(id, trash)) return why;
  catalog_.Refresh();
  return std::nullopt;
}

}  // namespace gps::forge
