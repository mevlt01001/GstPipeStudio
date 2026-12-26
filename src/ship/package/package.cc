// package.cc – see package.h.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "doc/privacy/privacy.h"
#include "engine/api/api.h"
#include "identifier/identifier.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"
#include "ship/manifest/manifest.h"
#include "ship/package/description.h"
#include "ship/package/documents.h"
#include "wire/wire.h"

namespace gps::ship {
namespace {

const char* const kRuntime[] = {"cpp/CMakeLists.txt",
                                "include/gps_runtime/abi.h",
                                "include/gps_runtime/opencv.hpp",
                                "include/gps_runtime/pipeline.hpp",
                                "python/README.md",
                                "python/example_host.py",
                                "python/gps_runtime/__init__.py",
                                "python/gps_runtime/_abi.py",
                                "python/gps_runtime/_video.py",
                                "python/pyproject.toml",
                                "src/pipeline.cpp"};

std::string FileName(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

std::optional<std::string> NameProblem(const std::string& name) {
  if (name.empty()) return "Module name cannot be empty.";
  const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
  if (!lower(name[0]) || !std::all_of(name.begin(), name.end(), [&](char c) {
        return lower(c) || (c >= '0' && c <= '9') || c == '_';
      })) {
    return "Module name must start with a lowercase letter and contain only "
           "lowercase letters, digits, and underscores.";
  }
  if (name.rfind("gst", 0) == 0) {
    return "Module name must not start with \"gst\".";  // GStreamer's loader
  }
  // takes it off
  // lib<name>.so
  return std::nullopt;
}

}  // namespace

std::string NameFor(std::string_view text) {
  const std::string name = Identifier(text, "pipeline_");
  if (name.empty()) return "pipeline";
  return name.starts_with("gst") ? "pipeline_" + name : name;
}

Suggestion SuggestFor(const std::string& conf_path) {
  if (conf_path.empty()) return {NameFor("pipeline"), ""};
  const std::size_t slash = conf_path.rfind('/');
  const std::string file =
      slash == std::string::npos ? conf_path : conf_path.substr(slash + 1);
  return {NameFor(file.substr(0, file.rfind('.'))),
          slash == std::string::npos ? "" : conf_path.substr(0, slash)};
}

namespace {

// What can be said without starting a program.
std::optional<std::string> Problem(const Order& order) {
  if (auto why = NameProblem(order.name)) return why;
  if (order.plan.elements.empty()) return "Cannot export an empty pipeline.";
  if (auto why = model::Check(order.plan)) return why->message;
  return std::nullopt;
}

std::optional<std::string> Problem(const Places& places) {
  if (places.folder.empty()) return "Output directory cannot be empty.";
  std::vector<std::string> kit{"package.cmake"};
  for (const char* file : kRuntime) {
    kit.push_back(std::string("runtime/") + file);
  }
  for (const std::string& file : kit) {
    if (!os::Exists(places.kit + "/" + file)) {
      return "The package kit was not found. Reinstall GstPipeStudio or set "
             "GPS_PACKAGE_KIT_DIR to the kit directory.";
    }
  }
  // A project folder may already contain a Python project or a CMake host.
  // Never replace its sources with our examples.
  for (const std::string_view file : kRuntime) {
    if (!file.starts_with("python/") && !file.starts_with("cpp/")) continue;
    const std::string path = places.folder + "/" + std::string(file);
    if (os::Exists(path) &&
        os::ReadFile(path) !=
            os::ReadFile(places.kit + "/runtime/" + std::string(file))) {
      return path + " already differs. Export to a fresh folder.";
    }
  }
  return std::nullopt;
}

std::string Failure(os::BuildResult::End end) {
  using End = os::BuildResult::End;
  switch (end) {
    case End::kOk:
      return "";
    case End::kMissingTool:
      return std::string(
                 "Packaging needs CMake, a C++ compiler and pkg-config.\n") +
             os::kInstallTools;
    case End::kMissingPackages:
      return std::string("The GStreamer development packages are missing.\n") +
             os::kInstallTools;
    case End::kConfigureFailed:
      return "CMake configuration failed.";
    case End::kCompileFailed:
      return "Module compilation failed.";
    case End::kStopped:
      return "The packaging was stopped.";
  }
  return "";
}

// The module's source and its CMake project, in folder.
std::optional<std::string> WriteSources(const std::string& folder,
                                        const Manifest& m,
                                        const model::Plan& plan) {
  if (auto why = os::WriteFileAtomic(
          folder + "/" + m.name + ".cpp",
          "#include \"module.h\"\n\nGPS_PACKAGED_PIPELINE(" + m.name +
              ",\n    " + CppLiteral(ToJson(m)) + ",\n    " +
              CppLiteral(wire::ToJson(plan)) + ")\n")) {
    return why;
  }
  return os::WriteFileAtomic(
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
  if (auto why = Problem(order)) return failed(*why);
  if (auto why = Problem(places)) return failed(*why);
  const auto described = Describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return failed(*why);
  const Manifest& manifest = std::get<Manifest>(described);

  // Built in a folder of its own, where it lies as it will in the package:
  // plugins/ beside the library.
  const os::TempFolder work("gps-ship");
  if (work.path().empty()) return failed("cannot make a temporary folder");
  const std::string source = work.path() + "/source",
                    made = work.path() + "/build",
                    library = "lib" + manifest.name + ".so";
  if (auto why = WriteSources(source, manifest, order.plan)) {
    return failed(*why);
  }
  std::vector<std::pair<std::string, std::string>>
      files;  // from -> its place in the package
  for (const char* file : kRuntime) {
    files.push_back({places.kit + "/runtime/" + file, file});
  }
  for (const auto& element : order.plan.elements) {
    const auto module = order.modules.find(element.factory);
    if (module == order.modules.end()) continue;
    files.push_back({module->second, "plugins/" + FileName(module->second)});
    if (auto why = os::CopyFile(files.back().first,
                                made + "/" + files.back().second)) {
      return failed(*why);
    }
  }
  const auto built = os::Build({source,
                                made,
                                {{"GPS_PACKAGE_KIT_DIR", places.kit}},
                                {"gstreamer-1.0", "gstreamer-base-1.0"}},
                               line, stop);
  out.diagnostics = built.diagnostics;
  if (built.end != os::BuildResult::End::kOk) {
    return failed(Failure(built.end) + os::Unexplained(built));
  }
  files.push_back({made + "/" + library,
                   library});  // the last one: who sees it sees all it needs

  const auto loaded = catalog.PluginFile(files.back().first);
  if (auto* why = std::get_if<std::string>(&loaded)) return failed(*why);
  const auto& elements = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::none_of(elements.begin(), elements.end(),
                   [&](const model::FactoryEntry& e) {
                     return e.factory == manifest.name;
                   })) {
    return failed("The module did not register the element " + manifest.name +
                  ".");
  }

  if (stop && stop()) return failed(Failure(os::BuildResult::End::kStopped));
  const doc::Shareable shown = ShownOf(order.plan);
  std::set<std::string> factories;
  for (const auto& element : order.plan.elements) {
    factories.insert(element.factory);
  }
  if (auto why =
          os::WriteFileAtomic(places.folder + "/gps/manifest.json",
                              ToJson(VisibleManifest(manifest, shown)))) {
    return failed(*why);
  }
  if (auto why = os::WriteFileAtomic(places.folder + "/gps/dependencies.json",
                                     Dependencies(factories))) {
    return failed(*why);
  }
  Package result{
      places.folder + "/" + library, places.folder + "/INTEGRATION.md",
      places.folder + "/example_host.cpp", manifest, shown.taken_out};
  if (auto why =
          os::WriteFileAtomic(result.guide, GuideText(manifest, shown))) {
    return failed(*why);
  }
  if (auto why =
          os::WriteFileAtomic(result.example, ExampleText(manifest.name))) {
    return failed(*why);
  }
  for (const auto& [from, place] : files) {
    if (auto why = os::CopyFile(from, places.folder + "/" + place)) {
      return failed(*why);
    }
  }
  out.package = std::move(result);
  return out;
}

std::string Warning(const Package& package) {
  if (package.readable.empty()) return "";
  std::string what;
  for (const std::string& one : package.readable) {
    what += (what.empty() ? "" : ", ") + one;
  }
  return "Anyone who gets " + FileName(package.library) +
         " can read in it: " + what +
         ".\nTo keep that out, save the pipeline without it, make the property "
         "a parameter if it is none yet, and let the program give the whole "
         "value before it starts: setParam(\"address\", \"...\").";
}

wire::ShipReply ReplyTo(const Outcome& outcome) {
  wire::ShipReply reply;
  reply.status = outcome.package ? "ok" : "error";
  reply.message = outcome.message;
  for (const os::Diagnostic& d : outcome.diagnostics) {
    reply.diagnostics.push_back(
        {d.file, d.line, d.column, d.severity, d.message});
  }
  if (!outcome.package) return reply;
  const Manifest& m = outcome.package->manifest;
  reply.name = m.name;
  reply.library = outcome.package->library;
  reply.guide = outcome.package->guide;
  reply.example = outcome.package->example;
  for (const Param& p : m.params) {
    reply.params.push_back(
        {p.name, p.element, p.property, NameOf(p.type), p.default_value});
  }
  for (const Port& p : m.ports) {
    reply.ports.push_back({p.name, p.element, p.pad, p.caps, p.is_src});
  }
  reply.readable = outcome.package->readable;
  return reply;
}

std::variant<Guide, std::string> GuideOf(engine::Catalog& catalog,
                                         const Order& order) {
  if (auto why = Problem(order)) return *why;
  const auto described = Describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return *why;
  return Guide{GuideText(std::get<Manifest>(described), ShownOf(order.plan))};
}

}  // namespace gps::ship
