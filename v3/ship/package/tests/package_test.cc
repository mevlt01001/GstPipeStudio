// package_test.cc – ship.package: what is refused, what a package says, what
// its folder holds; with a catalog and a toolchain that are stand-ins. The real
// ones are tested on gps-ship.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <sys/stat.h>

#include <cstdlib>
#include <fstream>
#include <map>

#include "os/files/files.h"
#include "ship/package/documents.h"
#include "testing/check.h"

using namespace gps;
using namespace gps::ship;
using gps::testing::contains;

namespace {

struct FakeCatalog : engine::Catalog {
  std::map<std::string, model::FactoryInfo> known;
  std::string plugin = "demo";  // the element the made library has
  std::function<void(const std::string&)> whileLoading;
  std::map<std::string, int> asked;

  model::FactoryInfo& add(const std::string& name) {
    model::FactoryInfo& info = known[name];
    info.entry.factory = name;
    info.entry.plugin = name + "plugin";
    return info;
  }
  model::VersionInfo version() override { return {}; }
  std::vector<model::FactoryEntry> factories() override { return {}; }
  std::variant<model::FactoryInfo, std::string> factory(
      const std::string& name) override {
    ++asked[name];
    if (known.count(name)) return known.at(name);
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
    if (whileLoading) whileLoading(path);
    if (plugin.empty()) return "cannot load " + path;
    model::FactoryEntry e;
    e.factory = plugin;
    return std::vector<model::FactoryEntry>{e};
  }
  void refresh() override {}
};

model::PadTemplateInfo pad(
    const std::string& name, bool isSrc,
    model::PadPresence presence = model::PadPresence::Always) {
  model::PadTemplateInfo p;
  p.name = name;
  p.isSrc = isSrc;
  p.presence = presence;
  p.caps = name + " caps";
  return p;
}

model::PropertyInfo property(const std::string& name, const std::string& kind,
                             bool writable = true, bool constructOnly = false) {
  model::PropertyInfo p;
  p.name = name;
  p.kind = kind;
  p.defaultValue = "the default";
  p.writable = writable;
  p.constructOnly = constructOnly;
  return p;
}

void script(const std::string& path, const std::string& body) {
  std::ofstream(path) << "#!/bin/sh\n" << body;
  chmod(path.c_str(), 0755);
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-v3-package");
  const std::string tools = tmp.path() + "/tools", kit = tmp.path() + "/kit",
                    out = tmp.path() + "/out", seen = tmp.path() + "/seen";
  for (const char* tool : {"pkg-config", "c++"}) {
    CHECK(!os::writeFileAtomic(tools + "/" + tool, ""));
    script(tools + "/" + tool, "");
  }
  // cmake -S <source> -B <build> ...: keeps the source for this test; cmake
  // --build <build>: makes the library
  auto compiler = [&](const std::string& body) {
    script(tools + "/cmake", "[ \"$1\" = --build ] || { /bin/rm -rf " + seen +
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
  catalog.add("src").padTemplates = {pad("src", true)};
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
  catalog.add("filter").padTemplates = {pad("sink", false), pad("src", true)};
  catalog.add("sink").padTemplates = {pad("sink", false)};
  catalog.add("mux").padTemplates = {
      pad("sink_%u", false, model::PadPresence::Request), pad("src", true),
      pad("extra", true, model::PadPresence::Sometimes)};

  Order order;
  order.name = "demo";
  order.plan.elements = {{"s", "src", {{"i", "7"}}, {}}, {"k", "sink", {}, {}}};
  order.plan.links = {{{"s", "src"}, {"k", "sink"}, "", {}}};
  const Places places{kit, out};
  auto pack = [&] { return package(catalog, order, places, {}, {}); };
  auto whyNot = [&] {
    const Outcome o = pack();
    CHECK(o.package ? o.message.empty() : !os::exists(out));
    return o.message;
  };
  auto named = [&](const std::string& name) {
    Order other = order;
    other.name = name;
    return package(catalog, other, places, {}, {}).message;
  };

  // before any program is started
  CHECK_EQ(named(""), std::string("Module name cannot be empty."));
  for (const char* bad : {"123bad", "BadUpper", "a-b", "_a", "é", "a b"})
    CHECK(contains(named(bad), "must start with a lowercase letter"));
  for (const char* good : {"a", "a_1", "cam2_gst"})
    CHECK(contains(named(good), "kit was not found"));  // the next question
  CHECK_EQ(named("gstdemo"),
           std::string("Module name must not start with \"gst\"."));
  CHECK_EQ(package(catalog, order, {kit, ""}, {}, {}).message,
           std::string("Output directory cannot be empty."));
  {
    Order empty = order;
    empty.plan = {};
    CHECK_EQ(package(catalog, empty, places, {}, {}).message,
             std::string("Cannot export an empty pipeline."));
    Order wrong = order;
    wrong.plan.links.push_back(wrong.plan.links[0]);
    CHECK(contains(package(catalog, wrong, places, {}, {}).message,
                   "has two links"));
  }
  for (const char* file : {"runtime/include/gps_runtime/abi.h",
                           "runtime/include/gps_runtime/pipeline.hpp",
                           "runtime/src/pipeline.cpp", "package.cmake"}) {
    CHECK(contains(whyNot(), "The package kit was not found."));
    CHECK(!os::writeFileAtomic(kit + "/" + file, file));
  }
  CHECK(catalog.asked.empty());

  // the name
  CHECK_EQ(named("mux"),
           std::string("The name mux is already a GStreamer element."));
  model::FactoryInfo& old = catalog.add("demo");  // a package made before
  old.entry.plugin = "demo", old.entry.klass = "Generic/Bin",
  old.author = "GstPipeStudio";
  const std::string taken = "The name demo is already a GStreamer element.";
  for (std::string* part : {&old.entry.plugin, &old.entry.klass, &old.author}) {
    const std::string was = *part;
    *part = "other";
    CHECK_EQ(whyNot(), taken);
    *part = was;
  }
  order.plan.elements.push_back({"self", "demo", {}, {}});
  CHECK_EQ(whyNot(), taken);
  order.plan.elements.pop_back();

  // the elements
  order.plan.elements.push_back({"n", "none", {}, {}});
  CHECK_EQ(whyNot(), std::string("n: no none"));
  catalog.add("none").entry.plugin = "gpsconf";
  CHECK_EQ(whyNot(), std::string("n is another pipeline file used as an "
                                 "element; use it as a template instead."));
  order.plan.elements.pop_back();

  // the parameters
  for (const char* bad : {"none", "made", "shown"}) {
    order.plan.params = {{"p", "s", bad}};
    CHECK_EQ(whyNot(), std::string("Parameter p: s.") + bad +
                           " is not a property that can be set.");
  }
  order.plan.params.clear();

  // the toolchain
  compiler("echo 'demo.cpp:3:1: error: no'; exit 1\n");
  Outcome o = pack();
  CHECK(!o.package && o.message == "Module compilation failed." &&
        o.diagnostics.size() == 1 && !os::exists(out));
  script(tools + "/cmake", "exit 1\n");
  CHECK(contains(whyNot(), "CMake configuration failed.\n$ "));
  script(tools + "/pkg-config", "exit 1\n");
  CHECK(contains(
      whyNot(),
      "The GStreamer development packages are missing.\nsudo apt install "));
  os::remove(tools + "/pkg-config");
  CHECK(contains(whyNot(),
                 "Packaging needs CMake, a C++ compiler and pkg-config.\nsudo "
                 "apt install "));
  script(tools + "/pkg-config", "");
  compiler(make);
  CHECK_EQ(package(catalog, order, places, {}, [] { return true; }).message,
           std::string("The packaging was stopped."));

  // the library
  catalog.plugin = "";
  CHECK(contains(whyNot(), "cannot load "));
  catalog.plugin = "other";
  CHECK_EQ(whyNot(),
           std::string("The module did not register the element demo."));
  catalog.plugin = "demo";
  bool asked = false;  // stopped while it is loaded: too late for the compiler,
                       // not for the folder
  catalog.whileLoading = [&](const std::string&) { asked = true; };
  CHECK_EQ(package(catalog, order, places, {}, [&] { return asked; }).message,
           std::string("The packaging was stopped."));
  CHECK(!os::exists(out));

  // a package: what is in it, what it says, what was compiled
  const std::string mine = tmp.path() + "/libgstmine.so",
                    late = tmp.path() + "/libgstlate.so",
                    unused = tmp.path() + "/libgstunused.so";
  CHECK(!os::writeFileAtomic(mine, "mine") &&
        !os::writeFileAtomic(late, "late") &&
        !os::writeFileAtomic(unused, "unused"));
  order.modules = {{"src", mine},
                   {"sink", mine},
                   {"mux", late},
                   {"none", unused}};  // the last is not in the plan
  order.plan.elements.push_back({"f", "filter", {}, {}});
  order.plan.elements.push_back({"m", "mux", {}, {}});
  order.plan.elements.push_back({"k2", "sink", {}, {}});
  for (const char* p : {"flag", "i", "u", "l", "ul", "f", "d", "e"})
    order.plan.params.push_back({std::string("p_") + p, "s", p});
  order.description = "It's \"quoted\" \\ ü";
  std::string beside;
  catalog.whileLoading = [&](const std::string& path) {
    beside = os::readFile(os::folderOf(path) + "/plugins/libgstmine.so")
                 .value_or("?");
  };
  catalog.asked.clear();
  std::vector<std::string> lines;
  o = package(catalog, order, places,
              [&](const std::string& l) { lines.push_back(l); }, {});
  CHECK_EQ(o.message, std::string());
  CHECK(o.package && !lines.empty());
  if (!o.package) return testing::finish("package_test");
  CHECK_EQ(
      beside,
      std::string("mine"));  // the library was loaded as it lies in the package
  CHECK(catalog.asked["sink"] == 1);  // of two
  CHECK_EQ(
      o.package->library + "|" + o.package->guide + "|" + o.package->example,
      out + "/libdemo.so|" + out + "/INTEGRATION.md|" + out +
          "/example_host.cpp");
  const auto tree = os::treeOf(out);
  CHECK(tree &&
        tree->files == std::vector<std::string>(
                           {"INTEGRATION.md", "example_host.cpp",
                            "include/gps_runtime/abi.h",
                            "include/gps_runtime/pipeline.hpp", "libdemo.so",
                            "plugins/libgstlate.so", "plugins/libgstmine.so",
                            "src/pipeline.cpp"}));
  CHECK_EQ(os::readFile(out + "/src/pipeline.cpp").value_or(""),
           std::string("runtime/src/pipeline.cpp"));
  CHECK_EQ(os::readFile(out + "/libdemo.so").value_or(""),
           std::string("made\n"));
  struct stat st{};
  CHECK(stat((out + "/libdemo.so").c_str(), &st) == 0 &&
        (st.st_mode & 0777) == 0755);

  const Manifest& m = o.package->manifest;
  CHECK_EQ(m.name + "|" + m.version + "|" + m.description,
           "demo|0.1.0|" + order.description);
  std::string said;
  for (const Port& p : m.ports)
    said += p.name + (p.isSrc ? " out " : " in ") + p.element + "." + p.pad +
            " " + p.caps + "; ";
  CHECK_EQ(
      said,
      std::string("f_sink in f.sink sink caps; f_src out f.src src caps; m_src "
                  "out m.src src caps; k2_sink in k2.sink sink caps; "));
  said.clear();
  for (const Param& p : m.params)
    said += p.name + " " + p.element + "." + p.property + " " + nameOf(p.type) +
            " " + p.defaultValue + "; ";
  CHECK_EQ(
      said,
      std::string("p_flag s.flag bool the default; p_i s.i int64 7; p_u s.u "
                  "int64 the default; p_l s.l int64 the default; "
                  "p_ul s.ul string the default; p_f s.f double the default; "
                  "p_d s.d double the default; p_e s.e string the default; "));
  const std::string source = os::readFile(seen + "/demo.cpp").value_or(""),
                    cmake = os::readFile(seen + "/CMakeLists.txt").value_or("");
  CHECK(contains(source,
                 "#include \"module.h\"\n\nGPS_PACKAGED_PIPELINE(demo,\n    "
                 "\"{\\\"name\\\":\\\"demo\\\""));
  CHECK(contains(source, "\"{\\\"elements\\\":["));
  CHECK(contains(cmake,
                 "include(${GPS_PACKAGE_KIT_DIR}/"
                 "package.cmake)\ngps_packaged_pipeline(demo demo.cpp)\n"));
  CHECK(contains(os::readFile(seen + "/args").value_or(""),
                 "-DGPS_PACKAGE_KIT_DIR=" + kit));

  // the guide
  const std::string guide = os::readFile(out + "/INTEGRATION.md").value_or("");
  for (const char* part :
       {"# demo — Compiled", "`libdemo.so`",
        "| `p_i` | `s` | `i` | int64 | `7` |",
        "| `f_sink` | `sink (input)` | `f.sink` | `sink caps` |",
        "// pipe->setParam(\"p_i\"",
        "g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl "
        "-lpthread",
        "gst-launch-1.0 demo", "   - f_src (setFrameCallback): src caps",
        "   - f_sink (pushFrame): sink caps", "## Threads"})
    CHECK(contains(guide, part));
  Manifest odd;
  odd.name = "odd";
  odd.params = {{"a", "e", "p", "x|y\nz", Param::Type::String}};
  CHECK(contains(guideText(odd), "`x\\|y z` |\n") &&
        contains(guideText(odd), "_None (self-contained pipeline)_"));
  CHECK(contains(guideText(Manifest{}), "_None_\n") &&
        !contains(guideText(Manifest{}), "3. Wire"));

  // again into the same folder: what is not the package's stays; the library
  // comes last
  CHECK(!os::writeFileAtomic(out + "/mine.txt", "mine") &&
        !os::writeFileAtomic(out + "/plugins/other.so", "other"));
  order.version = "2", order.description = "";
  o = pack();
  CHECK(o.package && o.package->manifest.version == "2" &&
        o.package->manifest.description ==
            "Compiled GstPipeStudio pipeline: demo");
  CHECK(os::exists(out + "/mine.txt") && os::exists(out + "/plugins/other.so"));
  os::remove(out + "/src");
  CHECK(!os::writeFileAtomic(out + "/src", "a file where a folder must be") &&
        !os::writeFileAtomic(out + "/libdemo.so", "the old one"));
  o = pack();
  CHECK(!o.package && contains(o.message, "cannot copy "));
  CHECK_EQ(os::readFile(out + "/libdemo.so").value_or(""),
           std::string("the old one"));

  // two open pads of one name
  order.plan.elements = {{"a", "filter", {}, {}}, {"a_b", "odd", {}, {}}};
  order.plan.params.clear();
  order.plan.links.clear();
  catalog.known["filter"].padTemplates = {pad("b_c", true)};
  catalog.add("odd").padTemplates = {pad("c", true)};
  CHECK_EQ(pack().message,
           std::string("Two open pads would both be called a_b_c."));
  return testing::finish("package_test");
}
