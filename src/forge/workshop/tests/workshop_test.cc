// workshop_test.cc – forge.workshop: the steps and where they end, with a
// catalog and a toolchain that are stand-ins. The real ones are tested on
// gps-element.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
namespace testing = gps::testing;
using gps::forge::Archetype;
using gps::forge::Entry;
using gps::forge::Installation;
using gps::forge::Name;
using gps::forge::Port;
using gps::forge::Spec;
using gps::forge::State;
using gps::forge::Workshop;
using gps::testing::Contains;

namespace {

struct FakeCatalog : engine::Catalog {
  std::vector<model::FactoryEntry> all;  // what the registry has
  std::map<std::string, std::vector<model::FactoryEntry>>
      in_file;  // what a plugin file has, by its name
  std::vector<model::FactoryEntry> after_refresh;
  int refreshed = 0;
  std::function<void()> while_loading;

  static model::FactoryEntry entry(const std::string& name) {
    model::FactoryEntry e;
    e.factory = name;
    return e;
  }
  model::VersionInfo Version() override { return {}; }
  std::vector<model::FactoryEntry> Factories() override { return all; }
  std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) override {
    for (const auto& e : all) {
      if (e.factory == name) return model::FactoryInfo{};
    }
    return "no " + name;
  }
  std::variant<std::vector<std::string>, std::string> Compatible(
      const std::string&) override {
    return std::string();
  }
  std::variant<model::ParsedCaps, std::string> Caps(
      const std::string&) override {
    return std::string();
  }
  std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
      const std::string& path) override {
    if (while_loading) while_loading();
    const auto found = in_file.find(path.substr(path.find_last_of('/') + 1));
    if (found == in_file.end()) return std::string("cannot load ") + path;
    return found->second;
  }
  void Refresh() override {
    ++refreshed;
    all.insert(all.end(), after_refresh.begin(), after_refresh.end());
  }
};

Spec spec(const std::string& id) {
  Spec s;
  s.id = id;
  s.long_name = "Element " + id;
  s.ports = {Port{}};
  s.ports[0].name = "sink";
  return s;
}

template <class T>
std::string WhyNot(const std::variant<T, std::string>& answer) {
  auto* why = std::get_if<std::string>(&answer);
  return why ? *why : "";
}

void Script(const std::string& path, const std::string& body) {
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-workshop");
  const std::string root = tmp.path() + "/plugins", sdk = tmp.path() + "/sdk",
                    tools = tmp.path() + "/tools",
                    module = root + "/el/build/libgstel.so";
  for (const char* tool : {"pkg-config", "c++"}) {
    GPS_CHECK(!os::WriteFileAtomic(tools + "/" + tool, ""));
    Script(tools + "/" + tool, "");
  }
  auto compiler = [&](const std::string& body) {
    Script(tools + "/cmake", "[ \"$1\" = --build ] || exit 0\n" + body);
  };
  const std::string make = "/bin/mkdir -p $2; echo made > " + module + "\n";
  compiler(make);
  setenv("PATH", tools.c_str(), 1);

  FakeCatalog catalog;
  Workshop shop(catalog, {root, sdk});
  auto state = [&] {
    return std::string(Name(shop.List().at(0).state)) + " " +
           Name(shop.List().at(0).installed);
  };
  auto build = [&] { return shop.Build("el", {}, {}); };
  auto edit = [&](const std::string& text) {
    GPS_CHECK(!os::WriteFileAtomic(root + "/el/el.cpp", text));
  };

  // create
  GPS_CHECK_EQ(WhyNot(shop.Create(spec("el"))),
               std::string("GStreamer's elements could not be listed."));
  catalog.all = {FakeCatalog::entry("tee")};
  GPS_CHECK_EQ(WhyNot(shop.Create(spec("tee"))),
               std::string("The factory ID tee is already in use."));
  GPS_CHECK(
      Contains(WhyNot(shop.Create(Spec{})), "Use a lowercase factory ID"));
  // begun by its kind: a script to go on from, where there is one
  Workshop begun(catalog, {tmp.path() + "/begun", sdk});
  GPS_CHECK_EQ(WhyNot(begun.Begin("tint", "Tint", Archetype::kVideoFilter)),
               std::string());
  GPS_CHECK(Contains(begun.Script("tint").script, "on frame(f):"));
  GPS_CHECK_EQ(WhyNot(begun.Begin("mix", "Mix", Archetype::kGeneralElement)),
               std::string());
  GPS_CHECK(!WhyNot(begun.Begin("tint", "Tint", Archetype::kSink)).empty());
  GPS_CHECK_EQ(WhyNot(shop.Create(spec("el"))), std::string());

  // build: each way it ends, and what is remembered of it
  GPS_CHECK_EQ(shop.Build("none", {}, {}).message,
               std::string("There is no plugin none."));
  GPS_CHECK(
      Contains(build().message, "GpsElementSdkConfig.cmake was not found."));
  GPS_CHECK(!os::WriteFileAtomic(sdk + "/cmake/GpsElementSdkConfig.cmake", ""));
  GPS_CHECK_EQ(state(), std::string("needs-build no"));  // nothing was tried

  GPS_CHECK(Contains(build().message, "cannot load " + module));
  GPS_CHECK_EQ(state(), std::string("failed no"));
  GPS_CHECK(Contains(shop.List()[0].error, "cannot load"));
  catalog.in_file["libgstel.so"] = {FakeCatalog::entry("other")};
  GPS_CHECK_EQ(
      build().message,
      std::string("The module did not register the expected factory el."));
  GPS_CHECK_EQ(WhyNot(shop.Install("el")),
               std::string("Build el before installing it."));
  catalog.in_file["libgstel.so"].push_back(FakeCatalog::entry("el"));

  compiler("echo 'el.cpp:3:1: error: no'; exit 1\n");
  auto report = build();
  GPS_CHECK(!report.ok && report.message == "Plugin compilation failed." &&
            report.diagnostics.size() == 1 && report.module.empty());
  Script(tools + "/cmake",
         "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21; do "
         "echo line $i; done; exit 1\n");
  report = build();  // no diagnostic says why: the end of the output does
  GPS_CHECK_EQ(report.message.substr(0, 35),
               std::string("CMake configuration failed.\nline 2\n"));
  GPS_CHECK(report.message.substr(report.message.size() - 8) == "\nline 21" &&
            shop.List()[0].error == report.message);
  Script(tools + "/pkg-config", "exit 1\n");
  GPS_CHECK(Contains(
      build().message,
      "The GStreamer development packages are missing.\nsudo apt install "));
  os::Remove(tools + "/pkg-config");
  GPS_CHECK(Contains(build().message,
                     "Custom plugins need CMake, a C++ compiler and "
                     "pkg-config.\nsudo apt install "));
  Script(tools + "/pkg-config", "");
  compiler(make);

  std::vector<std::string> lines;
  report =
      shop.Build("el", [&](const std::string& l) { lines.push_back(l); }, {});
  GPS_CHECK(report.ok && report.message.empty() && report.module == module &&
            !lines.empty() && lines.back() == "Verified GStreamer factory el");
  GPS_CHECK_EQ(state(), std::string("built no"));
  GPS_CHECK(shop.List()[0].error.empty() &&
            catalog.refreshed == 0);  // nothing is installed by it

  // install
  GPS_CHECK(Contains(WhyNot(shop.Install("el")),
                     "verified but could not be refreshed"));
  catalog.after_refresh = {FakeCatalog::entry("el")};
  const auto installed = shop.Install("el");
  GPS_CHECK(std::holds_alternative<Installation>(installed) &&
            std::get<Installation>(installed).module ==
                root + "/.bin/libgstel.so" &&
            std::get<Installation>(installed).factories ==
                std::vector<std::string>{"el"});
  GPS_CHECK(catalog.refreshed == 2 && state() == "built current" &&
            os::ReadFile(root + "/.bin/libgstel.so") == std::string("made\n"));

  // a build that is stopped, or whose sources change under it, leaves nothing
  // that can be installed
  report = shop.Build("el", {}, [] { return true; });
  GPS_CHECK(!report.ok && report.message == "The build was stopped." &&
            state() == "needs-build old" && shop.List()[0].error.empty());
  GPS_CHECK_EQ(WhyNot(shop.Install("el")),
               std::string("Build el before installing it."));
  catalog.while_loading = [&] { edit("changed"); };
  GPS_CHECK(
      Contains(build().message, "Plugin files changed during the build."));
  GPS_CHECK_EQ(state(), std::string("failed old"));
  // ... and a module that is another one by the time it was loaded is not the
  // one that is remembered
  catalog.while_loading = [&] {
    GPS_CHECK(!os::WriteFileAtomic(module, "swapped"));
  };
  build();
  GPS_CHECK_EQ(WhyNot(shop.Install("el")),
               std::string("Build el before installing it."));
  catalog.while_loading = {};
  GPS_CHECK(build().ok && WhyNot(shop.Install("el")).empty());
  edit("new");
  GPS_CHECK_EQ(state(), std::string("outdated current"));
  GPS_CHECK_EQ(WhyNot(shop.Install("el")),
               std::string("Build el before installing it."));
  if (geteuid() != 0) {  // what cannot be remembered is not built
    chmod((root + "/el").c_str(), 0555);
    GPS_CHECK(Contains(build().message, "cannot write"));
    chmod((root + "/el").c_str(), 0755);
  }

  // a module with two factories
  const std::string two = tmp.path() + "/libgsttwo.so";
  GPS_CHECK(!os::WriteFileAtomic(two, "two"));
  GPS_CHECK(Contains(WhyNot(shop.ImportModule(two)), "cannot load"));
  GPS_CHECK(Contains(WhyNot(shop.ImportModule(tmp.path() + "/two.so")),
                     "named libgst<name>.so"));
  auto in = FakeCatalog::entry("in"), out = FakeCatalog::entry("tee");
  in.is_source = true, in.long_name = "The in", in.klass = "Source/Test";
  out.is_sink = true;
  catalog.in_file["libgsttwo.so"] = {in, out};
  GPS_CHECK_EQ(WhyNot(shop.ImportModule(two)),
               std::string("The factory ID tee is already in use."));
  out.factory = "Out";
  catalog.in_file["libgsttwo.so"] = {in, out};
  GPS_CHECK(
      Contains(WhyNot(shop.ImportModule(two)), "Use a lowercase factory ID"));
  GPS_CHECK_EQ(shop.List().size(), size_t(1));
  out.factory = "out";
  catalog.in_file["libgsttwo.so"] = {in, out};
  catalog.after_refresh = {in, out};
  const auto imported = shop.ImportModule(two);
  GPS_CHECK(std::holds_alternative<Installation>(imported) &&
            std::get<Installation>(imported).factories ==
                std::vector<std::string>({"in", "out"}) &&
            std::get<Installation>(imported).module ==
                root + "/.bin/libgsttwo.so");
  const auto all = shop.List();
  GPS_CHECK(
      all.size() == 3 && all[1].spec.id == "in" &&
      all[1].spec.long_name == "The in" && all[1].spec.klass == "Source/Test" &&
      all[1].spec.ports.size() == 1 && all[1].spec.ports[0].name == "src" &&
      all[2].spec.long_name == "out" && all[2].spec.ports[0].name == "sink");
  GPS_CHECK_EQ(WhyNot(shop.Install("in")),
               std::string("This plugin has no buildable source."));
  GPS_CHECK_EQ(shop.Build("in", {}, {}).message,
               std::string("This plugin has no buildable source."));
  GPS_CHECK(Contains(WhyNot(shop.ImportModule(two)),
                     "A module named libgsttwo.so already exists."));

  // a folder of sources
  Workshop elsewhere(catalog, {tmp.path() + "/elsewhere", sdk});
  GPS_CHECK(WhyNot(elsewhere.Create(spec("far"))).empty());
  const auto brought = shop.ImportFolder(tmp.path() + "/elsewhere/far");
  GPS_CHECK(std::holds_alternative<Entry>(brought) &&
            std::get<Entry>(brought).folder == root + "/far" &&
            std::get<Entry>(brought).state == State::kNeedsBuild);
  GPS_CHECK(!os::CopyFile(tmp.path() + "/elsewhere/far/plugin.json",
                          tmp.path() + "/near/plugin.json"));
  GPS_CHECK(Contains(WhyNot(shop.ImportFolder(tmp.path() + "/near")),
                     "Choose a plugin source folder"));
  GPS_CHECK_EQ(WhyNot(shop.ImportFolder(tmp.path() + "/elsewhere/far")),
               std::string("The factory ID far is already in use."));
  return testing::Finish("workshop_test");
}
