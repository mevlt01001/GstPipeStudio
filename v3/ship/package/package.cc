// package.cc – see package.h. v2 studio/export/pipelinecompiler.cpp.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <algorithm>
#include <utility>

#include "cppliteral/cppliteral.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "ship/package/description.h"
#include "ship/package/documents.h"
#include "wire/wire.h"

namespace gps::ship {
namespace {

const char* const kRuntime[] = {"include/gps_runtime/abi.h",
                                "include/gps_runtime/pipeline.hpp",
                                "src/pipeline.cpp"};  // what a host compiles

std::string fileName(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

std::optional<std::string> nameProblem(const std::string& name) {
  if (name.empty()) return "Module name cannot be empty.";
  const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
  if (!lower(name[0]) || !std::all_of(name.begin(), name.end(), [&](char c) {
        return lower(c) || (c >= '0' && c <= '9') || c == '_';
      }))
    return "Module name must start with a lowercase letter and contain only "
           "lowercase letters, digits, and underscores.";
  if (name.rfind("gst", 0) == 0)
    return "Module name must not start with \"gst\".";  // GStreamer's loader
                                                        // takes it off
                                                        // lib<name>.so
  return std::nullopt;
}

// What can be said without starting a program.
std::optional<std::string> problem(const Order& order) {
  if (auto why = nameProblem(order.name)) return why;
  if (order.plan.elements.empty()) return "Cannot export an empty pipeline.";
  if (auto why = model::check(order.plan)) return why->message;
  return std::nullopt;
}

std::optional<std::string> problem(const Places& places) {
  if (places.folder.empty()) return "Output directory cannot be empty.";
  std::vector<std::string> kit{"package.cmake"};
  for (const char* file : kRuntime)
    kit.push_back(std::string("runtime/") + file);
  for (const std::string& file : kit) {
    if (!os::exists(places.kit + "/" + file))
      return "The package kit was not found. Reinstall GstPipeStudio or set "
             "GPS_PACKAGE_KIT_DIR to the kit directory.";
  }
  return std::nullopt;
}

std::string failure(os::BuildResult::End end) {
  using End = os::BuildResult::End;
  switch (end) {
    case End::Ok:
      return "";
    case End::MissingTool:
      return std::string(
                 "Packaging needs CMake, a C++ compiler and pkg-config.\n") +
             os::kInstallTools;
    case End::MissingPackages:
      return std::string("The GStreamer development packages are missing.\n") +
             os::kInstallTools;
    case End::ConfigureFailed:
      return "CMake configuration failed.";
    case End::CompileFailed:
      return "Module compilation failed.";
    case End::Stopped:
      return "The packaging was stopped.";
  }
  return "";
}

// The module's source and its CMake project, in folder.
std::optional<std::string> writeSources(const std::string& folder,
                                        const Manifest& m,
                                        const model::Plan& plan) {
  if (auto why = os::writeFileAtomic(
          folder + "/" + m.name + ".cpp",
          "#include \"module.h\"\n\nGPS_PACKAGED_PIPELINE(" + m.name +
              ",\n    " + cppLiteral(toJson(m)) + ",\n    " +
              cppLiteral(wire::toJson(plan)) + ")\n"))
    return why;
  return os::writeFileAtomic(
      folder + "/CMakeLists.txt",
      "cmake_minimum_required(VERSION 3.16)\n"
      "project(" +
          m.name +
          " LANGUAGES CXX)\n"
          "include(${GPS_PACKAGE_KIT_DIR}/package.cmake)\n"
          "gps_packaged_pipeline(" +
          m.name + " " + m.name + ".cpp)\n");
}

}  // namespace

Outcome package(engine::Catalog& catalog, const Order& order,
                const Places& places,
                const std::function<void(const std::string&)>& line,
                const std::function<bool()>& stop) {
  Outcome out;
  const auto failed = [&](const std::string& why) {
    out.message = why;
    return out;
  };
  if (auto why = problem(order)) return failed(*why);
  if (auto why = problem(places)) return failed(*why);
  const auto described = describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return failed(*why);
  const Manifest& manifest = std::get<Manifest>(described);

  // Built in a folder of its own, where it lies as it will in the package:
  // plugins/ beside the library.
  const os::TempFolder work("gps-ship");
  if (work.path().empty()) return failed("cannot make a temporary folder");
  const std::string source = work.path() + "/source",
                    made = work.path() + "/build",
                    library = "lib" + manifest.name + ".so";
  if (auto why = writeSources(source, manifest, order.plan))
    return failed(*why);
  std::vector<std::pair<std::string, std::string>>
      files;  // from -> its place in the package
  for (const char* file : kRuntime)
    files.push_back({places.kit + "/runtime/" + file, file});
  for (const auto& element : order.plan.elements) {
    const auto module = order.modules.find(element.factory);
    if (module == order.modules.end()) continue;
    files.push_back({module->second, "plugins/" + fileName(module->second)});
    if (auto why =
            os::copyFile(files.back().first, made + "/" + files.back().second))
      return failed(*why);
  }
  const auto built = os::build({source,
                                made,
                                {{"GPS_PACKAGE_KIT_DIR", places.kit}},
                                {"gstreamer-1.0", "gstreamer-base-1.0"}},
                               line, stop);
  out.diagnostics = built.diagnostics;
  if (built.end != os::BuildResult::End::Ok)
    return failed(failure(built.end) + os::unexplained(built));
  files.push_back({made + "/" + library,
                   library});  // the last one: who sees it sees all it needs

  const auto loaded = catalog.pluginFile(files.back().first);
  if (auto* why = std::get_if<std::string>(&loaded)) return failed(*why);
  const auto& elements = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::none_of(elements.begin(), elements.end(),
                   [&](const model::FactoryEntry& e) {
                     return e.factory == manifest.name;
                   }))
    return failed("The module did not register the element " + manifest.name +
                  ".");

  if (stop && stop()) return failed(failure(os::BuildResult::End::Stopped));
  Package result{places.folder + "/" + library,
                 places.folder + "/INTEGRATION.md",
                 places.folder + "/example_host.cpp", manifest};
  if (auto why = os::writeFileAtomic(result.guide, guideText(manifest)))
    return failed(*why);
  if (auto why =
          os::writeFileAtomic(result.example, exampleText(manifest.name)))
    return failed(*why);
  for (const auto& [from, place] : files) {
    if (auto why = os::copyFile(from, places.folder + "/" + place))
      return failed(*why);
  }
  out.package = std::move(result);
  return out;
}

wire::ShipReply replyTo(const Outcome& outcome) {
  wire::ShipReply reply;
  reply.status = outcome.package ? "ok" : "error";
  reply.message = outcome.message;
  for (const os::Diagnostic& d : outcome.diagnostics)
    reply.diagnostics.push_back(
        {d.file, d.line, d.column, d.severity, d.message});
  if (!outcome.package) return reply;
  const Manifest& m = outcome.package->manifest;
  reply.name = m.name;
  reply.library = outcome.package->library;
  reply.guide = outcome.package->guide;
  reply.example = outcome.package->example;
  for (const Param& p : m.params)
    reply.params.push_back(
        {p.name, p.element, p.property, nameOf(p.type), p.defaultValue});
  for (const Port& p : m.ports)
    reply.ports.push_back({p.name, p.element, p.pad, p.caps, p.isSrc});
  return reply;
}

std::variant<Guide, std::string> guideOf(engine::Catalog& catalog,
                                         const Order& order) {
  if (auto why = problem(order)) return *why;
  const auto described = describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return *why;
  return Guide{guideText(std::get<Manifest>(described))};
}

}  // namespace gps::ship
