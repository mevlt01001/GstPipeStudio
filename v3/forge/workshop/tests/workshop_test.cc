// workshop_test.cc – forge.workshop: the steps and where they end, with a
// catalog and a toolchain that are stand-ins. The real ones are tested on
// gps-element.
// SPDX-License-Identifier: MIT
#include "forge/workshop/workshop.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <map>

#include "os/files/files.h"
#include "testing/check.h"

using namespace gps;
using namespace gps::forge;
using gps::testing::contains;

namespace {

struct FakeCatalog : engine::Catalog {
  std::vector<model::FactoryEntry> all;  // what the registry has
  std::map<std::string, std::vector<model::FactoryEntry>>
      inFile;  // what a plugin file has, by its name
  std::vector<model::FactoryEntry> afterRefresh;
  int refreshed = 0;
  std::function<void()> whileLoading;

  static model::FactoryEntry entry(const std::string& name) {
    model::FactoryEntry e;
    e.factory = name;
    return e;
  }
  model::VersionInfo version() override { return {}; }
  std::vector<model::FactoryEntry> factories() override { return all; }
  std::variant<model::FactoryInfo, std::string> factory(
      const std::string& name) override {
    for (const auto& e : all)
      if (e.factory == name) return model::FactoryInfo{};
    return "no " + name;
  }
  std::variant<std::vector<std::string>, std::string> compatible(
      const std::string&) override {
    return std::string();
  }
  std::variant<model::ParsedCaps, std::string> caps(
      const std::string&) override {
    return std::string();
  }
  std::variant<std::vector<model::FactoryEntry>, std::string> pluginFile(
      const std::string& path) override {
    if (whileLoading) whileLoading();
    const auto found = inFile.find(path.substr(path.find_last_of('/') + 1));
    if (found == inFile.end()) return std::string("cannot load ") + path;
    return found->second;
  }
  void refresh() override {
    ++refreshed;
    all.insert(all.end(), afterRefresh.begin(), afterRefresh.end());
  }
};

Spec spec(const std::string& id) {
  Spec s;
  s.id = id;
  s.longName = "Element " + id;
  s.ports = {Port{}};
  s.ports[0].name = "sink";
  return s;
}

template <class T>
std::string whyNot(const std::variant<T, std::string>& answer) {
  auto* why = std::get_if<std::string>(&answer);
  return why ? *why : "";
}

void script(const std::string& path, const std::string& body) {
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-v3-workshop");
  const std::string root = tmp.path() + "/plugins", sdk = tmp.path() + "/sdk",
                    tools = tmp.path() + "/tools",
                    module = root + "/el/build/libgstel.so";
  for (const char* tool : {"pkg-config", "c++"}) {
    CHECK(!os::writeFileAtomic(tools + "/" + tool, ""));
    script(tools + "/" + tool, "");
  }
  auto compiler = [&](const std::string& body) {
    script(tools + "/cmake", "[ \"$1\" = --build ] || exit 0\n" + body);
  };
  const std::string make = "/bin/mkdir -p $2; echo made > " + module + "\n";
  compiler(make);
  setenv("PATH", tools.c_str(), 1);

  FakeCatalog catalog;
  Workshop shop(catalog, {root, sdk});
  auto state = [&] {
    return std::string(name(shop.list().at(0).state)) + " " +
           name(shop.list().at(0).installed);
  };
  auto build = [&] { return shop.build("el", {}, {}); };
  auto edit = [&](const std::string& text) {
    CHECK(!os::writeFileAtomic(root + "/el/el.cpp", text));
  };

  // create
  CHECK_EQ(whyNot(shop.create(spec("el"))),
           std::string("GStreamer's elements could not be listed."));
  catalog.all = {FakeCatalog::entry("tee")};
  CHECK_EQ(whyNot(shop.create(spec("tee"))),
           std::string("The factory ID tee is already in use."));
  CHECK(contains(whyNot(shop.create(Spec{})), "Use a lowercase factory ID"));
  CHECK_EQ(whyNot(shop.create(spec("el"))), std::string());

  // build: each way it ends, and what is remembered of it
  CHECK_EQ(shop.build("none", {}, {}).message,
           std::string("There is no plugin none."));
  CHECK(contains(build().message, "GpsElementSdkConfig.cmake was not found."));
  CHECK(!os::writeFileAtomic(sdk + "/cmake/GpsElementSdkConfig.cmake", ""));
  CHECK_EQ(state(), std::string("needs-build no"));  // nothing was tried

  CHECK(contains(build().message, "cannot load " + module));
  CHECK_EQ(state(), std::string("failed no"));
  CHECK(contains(shop.list()[0].error, "cannot load"));
  catalog.inFile["libgstel.so"] = {FakeCatalog::entry("other")};
  CHECK_EQ(build().message,
           std::string("The module did not register the expected factory el."));
  CHECK_EQ(whyNot(shop.install("el")),
           std::string("Build el before installing it."));
  catalog.inFile["libgstel.so"].push_back(FakeCatalog::entry("el"));

  compiler("echo 'el.cpp:3:1: error: no'; exit 1\n");
  auto report = build();
  CHECK(!report.ok && report.message == "Plugin compilation failed." &&
        report.diagnostics.size() == 1 && report.module.empty());
  script(tools + "/cmake",
         "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21; do "
         "echo line $i; done; exit 1\n");
  report = build();  // no diagnostic says why: the end of the output does
  CHECK_EQ(report.message.substr(0, 35),
           std::string("CMake configuration failed.\nline 2\n"));
  CHECK(report.message.substr(report.message.size() - 8) == "\nline 21" &&
        shop.list()[0].error == report.message);
  script(tools + "/pkg-config", "exit 1\n");
  CHECK(contains(
      build().message,
      "The GStreamer development packages are missing.\nsudo apt install "));
  os::remove(tools + "/pkg-config");
  CHECK(contains(build().message,
                 "Custom plugins need CMake, a C++ compiler and "
                 "pkg-config.\nsudo apt install "));
  script(tools + "/pkg-config", "");
  compiler(make);

  std::vector<std::string> lines;
  report =
      shop.build("el", [&](const std::string& l) { lines.push_back(l); }, {});
  CHECK(report.ok && report.message.empty() && report.module == module &&
        !lines.empty() && lines.back() == "Verified GStreamer factory el");
  CHECK_EQ(state(), std::string("built no"));
  CHECK(shop.list()[0].error.empty() &&
        catalog.refreshed == 0);  // nothing is installed by it

  // install
  CHECK(contains(whyNot(shop.install("el")),
                 "verified but could not be refreshed"));
  catalog.afterRefresh = {FakeCatalog::entry("el")};
  const auto installed = shop.install("el");
  CHECK(std::holds_alternative<Installation>(installed) &&
        std::get<Installation>(installed).module ==
            root + "/.bin/libgstel.so" &&
        std::get<Installation>(installed).factories ==
            std::vector<std::string>{"el"});
  CHECK(catalog.refreshed == 2 && state() == "built current" &&
        os::readFile(root + "/.bin/libgstel.so") == std::string("made\n"));

  // a build that is stopped, or whose sources change under it, leaves nothing
  // that can be installed
  report = shop.build("el", {}, [] { return true; });
  CHECK(!report.ok && report.message == "The build was stopped." &&
        state() == "needs-build old" && shop.list()[0].error.empty());
  CHECK_EQ(whyNot(shop.install("el")),
           std::string("Build el before installing it."));
  catalog.whileLoading = [&] { edit("changed"); };
  CHECK(contains(build().message, "Plugin files changed during the build."));
  CHECK_EQ(state(), std::string("failed old"));
  // ... and a module that is another one by the time it was loaded is not the
  // one that is remembered
  catalog.whileLoading = [&] {
    CHECK(!os::writeFileAtomic(module, "swapped"));
  };
  build();
  CHECK_EQ(whyNot(shop.install("el")),
           std::string("Build el before installing it."));
  catalog.whileLoading = {};
  CHECK(build().ok && whyNot(shop.install("el")).empty());
  edit("new");
  CHECK_EQ(state(), std::string("outdated current"));
  CHECK_EQ(whyNot(shop.install("el")),
           std::string("Build el before installing it."));
  if (geteuid() != 0) {  // what cannot be remembered is not built
    chmod((root + "/el").c_str(), 0555);
    CHECK(contains(build().message, "cannot write"));
    chmod((root + "/el").c_str(), 0755);
  }

  // a module with two factories
  const std::string two = tmp.path() + "/libgsttwo.so";
  CHECK(!os::writeFileAtomic(two, "two"));
  CHECK(contains(whyNot(shop.importModule(two)), "cannot load"));
  CHECK(contains(whyNot(shop.importModule(tmp.path() + "/two.so")),
                 "named libgst<name>.so"));
  auto in = FakeCatalog::entry("in"), out = FakeCatalog::entry("tee");
  in.isSource = true, in.longName = "The in", in.klass = "Source/Test";
  out.isSink = true;
  catalog.inFile["libgsttwo.so"] = {in, out};
  CHECK_EQ(whyNot(shop.importModule(two)),
           std::string("The factory ID tee is already in use."));
  out.factory = "Out";
  catalog.inFile["libgsttwo.so"] = {in, out};
  CHECK(contains(whyNot(shop.importModule(two)), "Use a lowercase factory ID"));
  CHECK_EQ(shop.list().size(), size_t(1));
  out.factory = "out";
  catalog.inFile["libgsttwo.so"] = {in, out};
  catalog.afterRefresh = {in, out};
  const auto imported = shop.importModule(two);
  CHECK(std::holds_alternative<Installation>(imported) &&
        std::get<Installation>(imported).factories ==
            std::vector<std::string>({"in", "out"}) &&
        std::get<Installation>(imported).module == root + "/.bin/libgsttwo.so");
  const auto all = shop.list();
  CHECK(all.size() == 3 && all[1].spec.id == "in" &&
        all[1].spec.longName == "The in" &&
        all[1].spec.klass == "Source/Test" && all[1].spec.ports.size() == 1 &&
        all[1].spec.ports[0].name == "src" && all[2].spec.longName == "out" &&
        all[2].spec.ports[0].name == "sink");
  CHECK_EQ(whyNot(shop.install("in")),
           std::string("This plugin has no buildable source."));
  CHECK_EQ(shop.build("in", {}, {}).message,
           std::string("This plugin has no buildable source."));
  CHECK(contains(whyNot(shop.importModule(two)),
                 "A module named libgsttwo.so already exists."));

  // a folder of sources
  Workshop elsewhere(catalog, {tmp.path() + "/elsewhere", sdk});
  CHECK(whyNot(elsewhere.create(spec("far"))).empty());
  const auto brought = shop.importFolder(tmp.path() + "/elsewhere/far");
  CHECK(std::holds_alternative<Entry>(brought) &&
        std::get<Entry>(brought).folder == root + "/far" &&
        std::get<Entry>(brought).state == State::NeedsBuild);
  CHECK(!os::copyFile(tmp.path() + "/elsewhere/far/plugin.json",
                      tmp.path() + "/near/plugin.json"));
  CHECK(contains(whyNot(shop.importFolder(tmp.path() + "/near")),
                 "Choose a plugin source folder"));
  CHECK_EQ(whyNot(shop.importFolder(tmp.path() + "/elsewhere/far")),
           std::string("The factory ID far is already in use."));
  return testing::finish("workshop_test");
}
