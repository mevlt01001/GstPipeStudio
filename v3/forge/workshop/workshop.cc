// workshop.cc – see workshop.h. The order of the steps and the messages are v2
// studio/plugins'.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <algorithm>

#include "forge/codegen/codegen.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"

namespace gps::forge {
namespace {

std::string failureOf(os::BuildResult::End end) {
  switch (end) {
    case os::BuildResult::End::Ok:
      return "";
    case os::BuildResult::End::MissingTool:
      return std::string(
                 "Custom plugins need CMake, a C++ compiler and "
                 "pkg-config.\n") +
             os::kInstallTools;
    case os::BuildResult::End::MissingPackages:
      return std::string("The GStreamer development packages are missing.\n") +
             os::kInstallTools;
    case os::BuildResult::End::ConfigureFailed:
      return "CMake configuration failed.";
    case os::BuildResult::End::CompileFailed:
      return "Plugin compilation failed.";
    case os::BuildResult::End::Stopped:
      return "The build was stopped.";
  }
  return "";
}

const char* const kNoSource = "This plugin has no buildable source.";

// What is known of a factory whose source is not: its definition is only shown.
Spec specOf(const model::FactoryEntry& factory) {
  Spec spec;
  spec.id = factory.factory;
  spec.longName = factory.longName.empty() ? factory.factory : factory.longName;
  spec.klass = factory.klass;
  spec.archetype = Archetype::GeneralElement;
  auto add = [&](const char* name, Direction direction) {
    Port port;
    port.name = name;
    port.direction = direction;
    port.caps = Caps::Any;
    spec.ports.push_back(port);
  };
  if (!factory.isSource) add("sink", Direction::Sink);
  if (!factory.isSink) add("src", Direction::Src);
  return spec;
}

}  // namespace

std::variant<Entry, std::string> Workshop::entry(const std::string& id) const {
  if (auto found = store_.find(id)) return std::move(*found);
  return "There is no plugin " + id + ".";
}

std::optional<std::string> Workshop::taken(
    const std::vector<std::string>& ids) {
  const auto known = catalog_.factories();
  if (known.empty()) return "GStreamer's elements could not be listed.";
  for (const std::string& id : ids)
    if (std::any_of(
            known.begin(), known.end(),
            [&](const model::FactoryEntry& f) { return f.factory == id; }))
      return "The factory ID " + id + " is already in use.";
  return std::nullopt;
}

std::variant<Entry, std::string> Workshop::create(const Spec& spec) {
  if (auto why = problem(spec)) return *why;
  if (auto why = taken({spec.id})) return *why;
  const Files files = generate(spec);
  if (auto why = store_.add(spec, {{sourceFile(spec.id), files.source},
                                   {kCMakeFile, files.cmake}}))
    return *why;
  return entry(spec.id);
}

std::variant<Entry, std::string> Workshop::update(const std::string& id,
                                                  const Spec& spec) {
  const auto now = entry(id);
  if (auto* why = std::get_if<std::string>(&now)) return *why;
  const Entry& old = std::get<Entry>(now);
  if (old.binaryOnly)
    return std::string("This plugin has no editable specification.");
  if (auto why = problem(spec)) return *why;
  if (spec.id != id || resolved(spec) != resolved(old.spec))
    return std::string(
        "The factory ID and resolved C++ base class are fixed after creation.");
  const auto source = store_.text(id, sourceFile(id)),
             cmake = store_.text(id, kCMakeFile);
  if (!source || !cmake)
    return "cannot read " + old.folder + "/" +
           (source ? kCMakeFile : sourceFile(id));
  const auto next = regenerate(spec, {*source, *cmake});
  if (auto* why = std::get_if<std::string>(&next)) return *why;
  const Files& files = std::get<Files>(next);
  if (auto why = store_.replace(
          spec, {{sourceFile(id), files.source}, {kCMakeFile, files.cmake}}))
    return *why;
  return entry(id);
}

std::variant<Source, std::string> Workshop::source(
    const std::string& id) const {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return *why;
  const Entry& element = std::get<Entry>(found);
  if (element.binaryOnly)
    return std::string("This plugin has no editable source.");
  auto text = store_.text(id, sourceFile(id));
  if (!text) return "cannot read " + element.source;
  return Source{element.source, std::move(*text)};
}

std::variant<Entry, std::string> Workshop::setSource(const std::string& id,
                                                     const std::string& text) {
  const auto now = source(id);
  if (auto* why = std::get_if<std::string>(&now)) return *why;
  if (auto why = store_.setText(id, sourceFile(id), text)) return *why;
  return entry(id);
}

std::optional<std::string> Workshop::verify(const std::string& id,
                                            const std::string& module) {
  const auto loaded = catalog_.pluginFile(module);
  if (auto* why = std::get_if<std::string>(&loaded)) return *why;
  const auto& made = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::any_of(made.begin(), made.end(), [&](const model::FactoryEntry& f) {
        return f.factory == id;
      }))
    return std::nullopt;
  return "The module did not register the expected factory " + id + ".";
}

BuildReport Workshop::build(const std::string& id,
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
  if (element.binaryOnly) return failed(kNoSource);
  const std::string package = options_.sdk + "/cmake";
  if (!os::exists(package + "/" + kSdkPackage + "Config.cmake"))
    return failed(std::string(kSdkPackage) +
                  "Config.cmake was not found. Reinstall GstPipeStudio or set "
                  "GPS_ELEMENT_SDK_DIR to the SDK directory.");

  const std::string sources = store_.fingerprint(id);
  if (sources.empty())
    return failed("cannot read the files in " + element.folder);
  // From here on nothing is verified: a build that is cut short leaves a module
  // that cannot be installed.
  if (auto why = store_.record(id, {})) return failed(*why);

  const auto made = os::build({element.folder,
                               store_.buildFolder(id),
                               {{std::string(kSdkPackage) + "_DIR", package}},
                               pkgConfigPackages()},
                              line, stop);
  report.diagnostics = made.diagnostics;
  std::string why = failureOf(made.end) + os::unexplained(made);
  if (made.end == os::BuildResult::End::Stopped) return failed(why);
  const std::string module = store_.moduleHash(
      id);  // before it is loaded: what is verified is what may be installed
  if (why.empty()) why = verify(id, store_.builtModule(id)).value_or("");
  if (store_.fingerprint(id) != sources)
    why =
        "Plugin files changed during the build. Build again to install the "
        "latest source.";
  const bool ok = why.empty();
  if (auto unwritten = store_.record(
          id, {ok ? sources : "", ok ? module : "", why, made.output}))
    return failed(*unwritten);
  if (!ok) return failed(why);
  report.ok = true;
  report.module = store_.builtModule(id);
  if (line) line("Verified GStreamer factory " + id);
  return report;
}

std::variant<Installation, std::string> Workshop::install(
    const std::string& id) {
  const auto found = entry(id);
  if (auto* why = std::get_if<std::string>(&found)) return *why;
  const Entry& element = std::get<Entry>(found);
  if (element.binaryOnly) return std::string(kNoSource);
  if (auto why = store_.publish(id)) return *why;
  catalog_.refresh();
  if (std::holds_alternative<std::string>(catalog_.factory(id)))
    return std::string(
        "The factory was verified but could not be refreshed in the active "
        "GStreamer registry.");
  return Installation{binaries(options_.root) + "/" + element.module, {id}};
}

std::variant<Entry, std::string> Workshop::importFolder(
    const std::string& folder) {
  const auto read = store_.definitionIn(folder);
  if (auto* why = std::get_if<std::string>(&read)) return *why;
  const Spec& spec = std::get<Spec>(read);
  if (auto why = taken({spec.id})) return *why;
  if (auto why = store_.addFolder(spec, folder)) return *why;
  return entry(spec.id);
}

std::variant<Installation, std::string> Workshop::importModule(
    const std::string& file) {
  if (auto why = store_.moduleProblem(file))
    return *why;  // before it is loaded
  const auto loaded = catalog_.pluginFile(file);
  if (auto* why = std::get_if<std::string>(&loaded)) return *why;
  std::vector<Spec> specs;
  Installation made{
      binaries(options_.root) + file.substr(file.find_last_of('/')), {}};
  for (const model::FactoryEntry& factory :
       std::get<std::vector<model::FactoryEntry>>(loaded)) {
    specs.push_back(specOf(factory));
    if (auto why = problem(specs.back())) return *why;
    made.factories.push_back(factory.factory);
  }
  if (specs.empty())
    return std::string("GStreamer could not verify the plugin module.");
  if (auto why = taken(made.factories)) return *why;
  if (auto why = store_.addModule(specs, file)) return *why;
  catalog_.refresh();
  std::string unseen;
  for (const std::string& id : made.factories)
    if (std::holds_alternative<std::string>(catalog_.factory(id)))
      unseen += (unseen.empty() ? "" : ", ") + id;
  if (!unseen.empty()) return "Unable to refresh imported factories: " + unseen;
  return made;
}

// ---- the answers

wire::ElementReply failure(const std::string& why) {
  wire::ElementReply reply;
  reply.status = "error";
  reply.message = why;
  return reply;
}

wire::ElementReply replyTo(const std::variant<Entry, std::string>& answer) {
  if (auto* why = std::get_if<std::string>(&answer)) return failure(*why);
  const Entry& entry = std::get<Entry>(answer);
  wire::ElementReply reply;
  reply.status = "ok";
  reply.id = entry.spec.id;
  reply.folder = entry.folder;
  reply.source = entry.source;
  return reply;
}

wire::ElementReply replyTo(
    const std::variant<Installation, std::string>& answer,
    const std::string& id) {
  if (auto* why = std::get_if<std::string>(&answer)) return failure(*why);
  wire::ElementReply reply;
  reply.status = "ok";
  reply.id = id;
  reply.module = std::get<Installation>(answer).module;
  reply.factories = std::get<Installation>(answer).factories;
  return reply;
}

wire::ElementReply replyTo(const BuildReport& report, const std::string& id) {
  wire::ElementReply reply;
  reply.status = report.ok ? "ok" : "error";
  reply.message = report.message;
  reply.id = id;
  reply.module = report.module;
  for (const os::Diagnostic& d : report.diagnostics)
    reply.diagnostics.push_back(
        {d.file, d.line, d.column, d.severity, d.message});
  return reply;
}

wire::ElementList listOf(const std::vector<Entry>& entries) {
  wire::ElementList list;
  for (const Entry& e : entries)
    list.plugins.push_back({e.spec.id, e.spec.longName, name(e.state),
                            name(e.installed), e.binaryOnly, e.folder, e.source,
                            e.error});
  return list;
}

}  // namespace gps::forge
