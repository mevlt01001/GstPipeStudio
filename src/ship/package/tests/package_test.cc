// package_test.cc – ship.package: what is refused, what a package says, what
// its folder holds; with a catalog and a toolchain that are stand-ins. The real
// ones are tested on gps-ship.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <stdlib.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"
#include "ship/manifest/manifest.h"
#include "ship/package/documents.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
namespace testing = gps::testing;
using gps::ship::GuideText;
using gps::ship::Manifest;
using gps::ship::NameFor;
using gps::ship::Order;
using gps::ship::Outcome;
using gps::ship::Package;
using gps::ship::Param;
using gps::ship::Places;
using gps::ship::Port;
using gps::ship::Warning;
using gps::testing::Contains;

namespace {

struct FakeCatalog : engine::Catalog {
  std::map<std::string, model::FactoryInfo> known;
  std::string plugin = "demo";  // the element the made library has
  std::function<void(const std::string&)> while_loading;
  std::map<std::string, int> asked;

  model::FactoryInfo& Add(const std::string& name) {
    model::FactoryInfo& info = known[name];
    info.entry.factory = name;
    info.entry.plugin = name + "plugin";
    return info;
  }
  model::VersionInfo Version() override { return {}; }
  std::vector<model::FactoryEntry> Factories() override { return {}; }
  std::variant<model::FactoryInfo, std::string> Factory(
      const std::string& name) override {
    ++asked[name];
    if (known.count(name)) return known.at(name);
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
    if (while_loading) while_loading(path);
    if (plugin.empty()) return "cannot load " + path;
    model::FactoryEntry e;
    e.factory = plugin;
    return std::vector<model::FactoryEntry>{e};
  }
  void Refresh() override {}
};

model::PadTemplateInfo Pad(
    const std::string& name, bool is_src,
    model::PadPresence presence = model::PadPresence::kAlways) {
  model::PadTemplateInfo p;
  p.name = name;
  p.is_src = is_src;
  p.presence = presence;
  p.caps = name + " caps";
  return p;
}

model::PropertyInfo property(const std::string& name, const std::string& kind,
                             bool writable = true,
                             bool construct_only = false) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = kind;
  p.default_value = "the default";
  p.writable = writable;
  p.construct_only = construct_only;
  return p;
}

void Script(const std::string& path, const std::string& body) {
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
}

}  // namespace

int main() {
  std::puts("-- a name made of a file's name");
  GPS_CHECK(NameFor("01-live-baseline") == "pipeline_01_live_baseline");
  GPS_CHECK(NameFor("Face Tracking.v2") == "face_tracking_v2");
  GPS_CHECK(NameFor("gst_demo") == "pipeline_gst_demo");
  GPS_CHECK(NameFor("__") == "pipeline");
  GPS_CHECK(NameFor("ok") == "ok");
  {
    using gps::ship::SuggestFor;
    const auto a = SuggestFor("/x/y/01-live-baseline.conf");
    GPS_CHECK(a.name == "pipeline_01_live_baseline" && a.folder == "/x/y");
    const auto b = SuggestFor("");
    GPS_CHECK(b.name == "pipeline" && b.folder.empty());
    GPS_CHECK(SuggestFor("/demo").name == "demo" &&
              SuggestFor("/demo").folder.empty());
  }

  os::TempFolder tmp("gps-package");
  const std::string tools = tmp.path() + "/tools", kit = tmp.path() + "/kit",
                    out = tmp.path() + "/out", seen = tmp.path() + "/seen";
  for (const char* tool : {"pkg-config", "c++"}) {
    GPS_CHECK(!os::WriteFileAtomic(tools + "/" + tool, ""));
    Script(tools + "/" + tool, "");
  }
  // cmake -S <source> -B <build> ...: keeps the source for this test; cmake
  // --build <build>: makes the library
  auto compiler = [&](const std::string& body) {
    Script(tools + "/cmake", "[ \"$1\" = --build ] || { /bin/rm -rf " + seen +
                                 "; /bin/cp -r $2 " + seen +
                                 "; echo \"$@\" > " + seen +
                                 "/args; exit 0; }\n" + body);
  };
  const std::string make =
      "/bin/mkdir -p $2; echo made > $2/libdemo.so; /bin/chmod 755 "
      "$2/libdemo.so\n";
  compiler(make);
  setenv("PATH", tools.c_str(), 1);

  FakeCatalog catalog;
  catalog.Add("src").pad_templates = {Pad("src", true)};
  catalog.known["src"].properties = {property("flag", "boolean"),
                                     property("i", "int"),
                                     property("u", "uint"),
                                     property("l", "int64"),
                                     property("ul", "uint64"),
                                     property("f", "float"),
                                     property("d", "double"),
                                     property("e", "enum"),
                                     property("made", "int", true, true),
                                     property("shown", "int", false)};
  catalog.Add("filter").pad_templates = {Pad("sink", false), Pad("src", true)};
  catalog.Add("sink").pad_templates = {Pad("sink", false)};
  catalog.Add("mux").pad_templates = {
      Pad("sink_%u", false, model::PadPresence::kRequest), Pad("src", true),
      Pad("extra", true, model::PadPresence::kSometimes)};

  Order order;
  order.name = "demo";
  order.plan.elements = {{"s", "src", {{"i", "7"}}, {}}, {"k", "sink", {}, {}}};
  order.plan.links = {{{"s", "src"}, {"k", "sink"}, "", {}}};
  const Places places{kit, out};
  auto pack = [&] { return package(catalog, order, places, {}, {}); };
  auto why_not = [&] {
    const Outcome o = pack();
    GPS_CHECK(o.package ? o.message.empty() : !os::Exists(out));
    return o.message;
  };
  auto named = [&](const std::string& name) {
    Order other = order;
    other.name = name;
    return package(catalog, other, places, {}, {}).message;
  };

  // before any program is started
  GPS_CHECK_EQ(named(""), std::string("Module name cannot be empty."));
  for (const char* bad : {"123bad", "BadUpper", "a-b", "_a", "é", "a b"}) {
    GPS_CHECK(Contains(named(bad), "must start with a lowercase letter"));
  }
  for (const char* good : {"a", "a_1", "cam2_gst"}) {
    GPS_CHECK(Contains(named(good), "kit was not found"));  // the next question
  }
  GPS_CHECK_EQ(named("gstdemo"),
               std::string("Module name must not start with \"gst\"."));
  GPS_CHECK_EQ(package(catalog, order, {kit, ""}, {}, {}).message,
               std::string("Output directory cannot be empty."));
  {
    Order empty = order;
    empty.plan = {};
    GPS_CHECK_EQ(package(catalog, empty, places, {}, {}).message,
                 std::string("Cannot export an empty pipeline."));
    Order wrong = order;
    wrong.plan.links.push_back(wrong.plan.links[0]);
    GPS_CHECK(Contains(package(catalog, wrong, places, {}, {}).message,
                       "has two links"));
  }
  for (const char* file :
       {"runtime/cpp/CMakeLists.txt", "runtime/include/gps_runtime/abi.h",
        "runtime/include/gps_runtime/opencv.hpp",
        "runtime/include/gps_runtime/pipeline.hpp",
        "runtime/python/README.md",
        "runtime/python/example_host.py",
        "runtime/python/gps_runtime/__init__.py",
        "runtime/python/gps_runtime/_abi.py",
        "runtime/python/gps_runtime/_video.py", "runtime/python/pyproject.toml",
        "runtime/src/pipeline.cpp", "package.cmake"}) {
    GPS_CHECK(Contains(why_not(), "The package kit was not found."));
    GPS_CHECK(!os::WriteFileAtomic(kit + "/" + file, file));
  }
  GPS_CHECK(catalog.asked.empty());

  for (const char* file : {"python/pyproject.toml", "cpp/CMakeLists.txt"}) {
    const std::string path = out + "/" + file;
    GPS_CHECK(!os::WriteFileAtomic(path, "my project"));
    GPS_CHECK(Contains(pack().message, "Export to a fresh folder"));
    GPS_CHECK_EQ(os::ReadFile(path).value_or(""), "my project");
    GPS_CHECK(!os::Exists(out + "/gps/manifest.json"));
    os::Remove(out);
  }

  // the name
  GPS_CHECK_EQ(named("mux"),
               std::string("The name mux is already a GStreamer element."));
  model::FactoryInfo& old = catalog.Add("demo");  // a package made before
  old.entry.plugin = "demo", old.entry.klass = "Generic/Bin",
  old.author = "GstPipeStudio";
  const std::string taken = "The name demo is already a GStreamer element.";
  for (std::string* part : {&old.entry.plugin, &old.entry.klass, &old.author}) {
    const std::string was = *part;
    *part = "other";
    GPS_CHECK_EQ(why_not(), taken);
    *part = was;
  }
  order.plan.elements.push_back({"self", "demo", {}, {}});
  GPS_CHECK_EQ(why_not(), taken);
  order.plan.elements.pop_back();

  // the elements
  order.plan.elements.push_back({"n", "none", {}, {}});
  GPS_CHECK_EQ(why_not(), std::string("n: no none"));
  catalog.Add("none").entry.plugin = "gpsconf";
  GPS_CHECK_EQ(why_not(),
               std::string("n is another pipeline file used as an "
                           "element; use it as a template instead."));
  order.plan.elements.pop_back();

  // the parameters
  for (const char* bad : {"none", "made", "shown"}) {
    order.plan.params = {{"p", "s", bad}};
    GPS_CHECK_EQ(why_not(), std::string("Parameter p: s.") + bad +
                                " is not a property that can be set.");
  }
  order.plan.params.clear();

  // the toolchain
  compiler("echo 'demo.cpp:3:1: error: no'; exit 1\n");
  Outcome o = pack();
  GPS_CHECK(!o.package && o.message == "Module compilation failed." &&
            o.diagnostics.size() == 1 && !os::Exists(out));
  Script(tools + "/cmake", "exit 1\n");
  GPS_CHECK(Contains(why_not(), "CMake configuration failed.\n$ "));
  Script(tools + "/pkg-config", "exit 1\n");
  GPS_CHECK(Contains(
      why_not(),
      "The GStreamer development packages are missing.\nsudo apt install "));
  os::Remove(tools + "/pkg-config");
  GPS_CHECK(
      Contains(why_not(),
               "Packaging needs CMake, a C++ compiler and pkg-config.\nsudo "
               "apt install "));
  Script(tools + "/pkg-config", "");
  compiler(make);
  GPS_CHECK_EQ(package(catalog, order, places, {}, [] { return true; }).message,
               std::string("The packaging was stopped."));

  // the library
  catalog.plugin = "";
  GPS_CHECK(Contains(why_not(), "cannot load "));
  catalog.plugin = "other";
  GPS_CHECK_EQ(why_not(),
               std::string("The module did not register the element demo."));
  catalog.plugin = "demo";
  bool asked = false;  // stopped while it is loaded: too late for the compiler,
                       // not for the folder
  catalog.while_loading = [&](const std::string&) { asked = true; };
  GPS_CHECK_EQ(
      package(catalog, order, places, {}, [&] { return asked; }).message,
      std::string("The packaging was stopped."));
  GPS_CHECK(!os::Exists(out));

  // a package: what is in it, what it says, what was compiled
  const std::string mine = tmp.path() + "/libgstmine.so",
                    late = tmp.path() + "/libgstlate.so",
                    unused = tmp.path() + "/libgstunused.so";
  GPS_CHECK(!os::WriteFileAtomic(mine, "mine") &&
            !os::WriteFileAtomic(late, "late") &&
            !os::WriteFileAtomic(unused, "unused"));
  order.modules = {{"src", mine},
                   {"sink", mine},
                   {"mux", late},
                   {"none", unused}};  // the last is not in the plan
  order.plan.elements.push_back({"f", "filter", {}, {}});
  order.plan.elements.push_back({"m", "mux", {}, {}});
  order.plan.elements.push_back({"k2", "sink", {}, {}});
  for (const char* p : {"flag", "i", "u", "l", "ul", "f", "d", "e"}) {
    order.plan.params.push_back({std::string("p_") + p, "s", p});
  }
  order.description = "It's \"quoted\" \\ ü";
  std::string beside;
  catalog.while_loading = [&](const std::string& path) {
    beside = os::ReadFile(os::FolderOf(path) + "/plugins/libgstmine.so")
                 .value_or("?");
  };
  catalog.asked.clear();
  std::vector<std::string> lines;
  o = package(catalog, order, places,
              [&](const std::string& l) { lines.push_back(l); }, {});
  GPS_CHECK_EQ(o.message, std::string());
  GPS_CHECK(o.package && !lines.empty());
  if (!o.package) return testing::Finish("package_test");
  GPS_CHECK_EQ(
      beside,
      std::string("mine"));  // the library was loaded as it lies in the package
  GPS_CHECK(catalog.asked["sink"] == 1);  // of two
  GPS_CHECK_EQ(
      o.package->library + "|" + o.package->guide + "|" + o.package->example,
      out + "/libdemo.so|" + out + "/INTEGRATION.md|" + out +
          "/example_host.cpp");
  const auto tree = os::TreeOf(out);
  GPS_CHECK(tree && tree->files == std::vector<std::string>({
                                       "INTEGRATION.md",
                                       "cpp/CMakeLists.txt",
                                       "example_host.cpp",
                                       "gps/dependencies.json",
                                       "gps/manifest.json",
                                       "include/gps_runtime/abi.h",
                                       "include/gps_runtime/opencv.hpp",
                                       "include/gps_runtime/pipeline.hpp",
                                       "libdemo.so",
                                       "plugins/libgstlate.so",
                                       "plugins/libgstmine.so",
                                       "python/README.md",
                                       "python/example_host.py",
                                       "python/gps_runtime/__init__.py",
                                       "python/gps_runtime/_abi.py",
                                       "python/gps_runtime/_video.py",
                                       "python/pyproject.toml",
                                       "src/pipeline.cpp",
                                   }));
  GPS_CHECK_EQ(os::ReadFile(out + "/src/pipeline.cpp").value_or(""),
               std::string("runtime/src/pipeline.cpp"));
  GPS_CHECK_EQ(os::ReadFile(out + "/libdemo.so").value_or(""),
               std::string("made\n"));
  struct stat st{};
  GPS_CHECK(stat((out + "/libdemo.so").c_str(), &st) == 0 &&
            (st.st_mode & 0777) == 0755);

  const Manifest& m = o.package->manifest;
  GPS_CHECK_EQ(m.name + "|" + m.version + "|" + m.description,
               "demo|0.1.0|" + order.description);
  std::string said;
  for (const Port& p : m.ports) {
    said += p.name + (p.is_src ? " out " : " in ") + p.element + "." + p.pad +
            " " + p.caps + "; ";
  }
  GPS_CHECK_EQ(
      said,
      std::string("f_sink in f.sink sink caps; f_src out f.src src caps; m_src "
                  "out m.src src caps; k2_sink in k2.sink sink caps; "));
  said.clear();
  for (const Param& p : m.params) {
    said += p.name + " " + p.element + "." + p.property + " " + NameOf(p.type) +
            " " + p.default_value + "; ";
  }
  GPS_CHECK_EQ(
      said,
      std::string("p_flag s.flag bool the default; p_i s.i int64 7; p_u s.u "
                  "int64 the default; p_l s.l int64 the default; "
                  "p_ul s.ul string the default; p_f s.f double the default; "
                  "p_d s.d double the default; p_e s.e string the default; "));
  const std::string source = os::ReadFile(seen + "/demo.cpp").value_or(""),
                    cmake = os::ReadFile(seen + "/CMakeLists.txt").value_or("");
  GPS_CHECK(
      Contains(source,
               "#include \"module.h\"\n\nGPS_PACKAGED_PIPELINE(demo,\n    "
               "\"{\\\"name\\\":\\\"demo\\\""));
  GPS_CHECK(Contains(source, "\"{\\\"elements\\\":["));
  GPS_CHECK(Contains(cmake,
                     "include(${GPS_PACKAGE_KIT_DIR}/"
                     "package.cmake)\ngps_packaged_pipeline(demo demo.cpp)\n"));
  GPS_CHECK(Contains(os::ReadFile(seen + "/args").value_or(""),
                     "-DGPS_PACKAGE_KIT_DIR=" + kit));

  // the guide
  const std::string guide = os::ReadFile(out + "/INTEGRATION.md").value_or("");
  for (const char* part :
       {"# demo — Compiled", "`libdemo.so`",
        "| `p_i` | `s` | `i` | int64 | `7` |",
        "| `f_sink` | `sink (input)` | `f.sink` | `sink caps` |",
        "// pipe->setParam(\"p_i\"",
        "g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl "
        "-lpthread",
        "gst-launch-1.0 demo", "   - f_src (setFrameCallback): src caps",
        "   - f_sink (pushFrame): sink caps", "## C++ threads",
        "pipe.read_frame(\"f_src\")", "pipe.push_frame(\"f_sink\"",
        "python/example_host.py", "GpsRuntimeSdk::Runtime"}) {
    GPS_CHECK(Contains(guide, part));
  }
  Manifest odd;
  odd.name = "odd";
  odd.params = {{"a", "e", "p", "x|y\nz", Param::Type::kString}};
  GPS_CHECK(Contains(GuideText(odd, {}), "`x\\|y z` |\n") &&
            Contains(GuideText(odd, {}), "_None (self-contained pipeline)_"));
  GPS_CHECK(Contains(GuideText(Manifest{}, {}), "_None_\n") &&
            !Contains(GuideText(Manifest{}, {}), "3. Wire"));

  std::puts("-- a password: not in the guide, and one is told of it");
  GPS_CHECK(o.package->readable.empty() && Warning(*o.package).empty());
  GPS_CHECK(!Contains(guide, "private"));
  catalog.known["src"].properties.push_back(property("location", "string"));
  const Order without = order;
  order.plan.elements[0].props["location"] = "rtsp://admin:hunter2@10.0.0.5/a";
  order.plan.params.push_back({"address", "s", "location"});
  const Outcome secret = pack();
  GPS_CHECK(secret.package && secret.package->readable.size() == 1);
  if (secret.package) {
    const std::string told =
        os::ReadFile(secret.package->guide).value_or("hunter2");
    const auto json = os::ReadFile(out + "/gps/manifest.json");
    GPS_CHECK(json && !Contains(*json, "hunter2") &&
              Contains(*json, "address"));
    GPS_CHECK(!Contains(told, "hunter2") && Contains(told, "10.0.0.5/a"));
    GPS_CHECK(Contains(told, "without what is private in it: `address`"));
    GPS_CHECK(Contains(Warning(*secret.package), "libdemo.so can read in it"));
    GPS_CHECK(!Contains(Warning(*secret.package), "hunter2"));
  }
  order = without;

  // again into the same folder: what is not the package's stays; the library
  // comes last
  GPS_CHECK(!os::WriteFileAtomic(out + "/mine.txt", "mine") &&
            !os::WriteFileAtomic(out + "/plugins/other.so", "other"));
  order.version = "2", order.description = "";
  o = pack();
  GPS_CHECK(o.package && o.package->manifest.version == "2" &&
            o.package->manifest.description ==
                "Compiled GstPipeStudio pipeline: demo");
  GPS_CHECK(os::Exists(out + "/mine.txt") &&
            os::Exists(out + "/plugins/other.so"));
  os::Remove(out + "/src");
  GPS_CHECK(
      !os::WriteFileAtomic(out + "/src", "a file where a folder must be") &&
      !os::WriteFileAtomic(out + "/libdemo.so", "the old one"));
  o = pack();
  GPS_CHECK(!o.package && Contains(o.message, "cannot copy "));
  GPS_CHECK_EQ(os::ReadFile(out + "/libdemo.so").value_or(""),
               std::string("the old one"));

  // two open pads of one name
  order.plan.elements = {{"a", "filter", {}, {}}, {"a_b", "odd", {}, {}}};
  order.plan.params.clear();
  order.plan.links.clear();
  catalog.known["filter"].pad_templates = {Pad("b_c", true)};
  catalog.Add("odd").pad_templates = {Pad("c", true)};
  GPS_CHECK_EQ(pack().message,
               std::string("Two open pads would both be called a_b_c."));
  return testing::Finish("package_test");
}
