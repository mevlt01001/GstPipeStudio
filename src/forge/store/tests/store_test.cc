// store_test.cc – forge.store: what is an element and what is not, making one,
// and that a failed change changes nothing.
// SPDX-License-Identifier: MIT
#include "forge/store/store.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <variant>

#include "forge/spec/spec.h"
#include "json/json.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace json = gps::json;
namespace os = gps::os;
namespace testing = gps::testing;
using gps::forge::Binaries;
using gps::forge::Entry;
using gps::forge::Installed;
using gps::forge::Name;
using gps::forge::Port;
using gps::forge::Spec;
using gps::forge::State;
using gps::forge::Store;

namespace {

Spec spec(const std::string& id) {
  Spec s;
  s.id = id;
  s.long_name = "Element " + id;
  s.ports = {Port{}};
  s.ports[0].name = "sink";
  return s;
}

std::string Ids(const Store& store) {
  std::string out;
  for (const Entry& e : store.List()) out += e.spec.id + " ";
  return out;
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-store");
  const std::string root = tmp.path() + "/plugins";
  Store store(root);
  GPS_CHECK(store.List().empty() &&
            !os::Exists(root));  // looking makes nothing

  GPS_CHECK(!store.Add(spec("zoom"),
                       {{"zoom.cpp", "code"}, {"CMakeLists.txt", "make"}}));
  GPS_CHECK(!store.Add(spec("blur"), {{"blur.cpp", "b"}}));
  GPS_CHECK_EQ(Ids(store), std::string("blur zoom "));
  const auto zoom = store.Find("zoom");
  GPS_CHECK(zoom && zoom->spec.long_name == "Element zoom" &&
            zoom->folder == root + "/zoom" &&
            zoom->source == root + "/zoom/zoom.cpp" &&
            zoom->module == "libgstzoom.so" && !zoom->binary_only);
  GPS_CHECK(store.Text("zoom", "zoom.cpp") == std::string("code") &&
            !store.Text("zoom", "none"));
  GPS_CHECK(
      testing::Contains(store.Text("zoom", "plugin.json").value_or(""),
                        "\n    \"id\": \"zoom\",\n"));  // for people to read
  GPS_CHECK(!store.Find("none") && !store.Find("../plugins/zoom"));

  GPS_CHECK_EQ(store.Add(spec("zoom"), {}).value_or(""),
               std::string("The factory ID zoom is already in use."));
  auto write = [&](const std::string& path, const std::string& text) {
    GPS_CHECK(!os::WriteFileAtomic(root + "/" + path, text));
  };
  const std::string manifest = *store.Text("zoom", "plugin.json");
  auto manifest_of = [&](const std::string& id, const std::string& more) {
    std::string text = manifest;
    text.replace(text.find("\"zoom\""), 6, "\"" + id + "\"" + more);
    return text;
  };
  // what is no element
  write("broken/plugin.json", "{");
  write("empty/notes.txt", "");
  write("other_name/plugin.json", manifest);
  write(".hidden/plugin.json", manifest_of("hidden", ""));
  write("unknown/plugin.json", manifest_of("unknown", ",\"what\":1"));
  write("escape/plugin.json", manifest_of("escape", ",\"module\":\"../x.so\""));
  write("loose", "a file");
  GPS_CHECK(symlink("zoom", (root + "/link").c_str()) == 0);
  GPS_CHECK_EQ(Ids(store), std::string("blur zoom "));
  GPS_CHECK_EQ(
      store.Add(spec("empty"), {}).value_or(""),
      std::string(
          "The factory ID empty is already in use."));  // a folder of that name

  // a module that came without its source, and takes a name
  write("imported/plugin.json",
        manifest_of("imported",
                    ",\"binaryOnly\":true,\"module\":\"libgstshared.so\""));
  const auto imported = store.Find("imported");
  GPS_CHECK(imported && imported->binary_only &&
            imported->module == "libgstshared.so" && imported->source.empty());
  GPS_CHECK_EQ(
      store.Add(spec("shared"), {}).value_or(""),
      std::string("The module name libgstshared.so is already in use."));
  GPS_CHECK(!os::Exists(root + "/shared"));

  // a change: all of it or nothing
  Spec next = spec("zoom");
  next.long_name = "Zoom 2";
  GPS_CHECK(!store.Replace(
      next, {{"zoom.cpp", "code 2"}, {"CMakeLists.txt", "make 2"}}));
  GPS_CHECK(store.Find("zoom")->spec.long_name == "Zoom 2" &&
            store.Text("zoom", "zoom.cpp") == std::string("code 2"));
  next.long_name = "Zoom 3";
  GPS_CHECK(testing::Contains(
      store.Replace(next, {{"zoom.cpp", "code 3"}, {"missing.txt", "x"}})
          .value_or(""),
      "missing.txt"));
  GPS_CHECK(store.Find("zoom")->spec.long_name == "Zoom 2" &&
            store.Text("zoom", "zoom.cpp") == std::string("code 2") &&
            store.Text("zoom", "CMakeLists.txt") == std::string("make 2"));

  if (geteuid() != 0) {  // a folder that cannot be written in: said, and
                         // nothing half made is left
    chmod(root.c_str(), 0555);
    GPS_CHECK(store.Add(spec("late"), {}).has_value());
    chmod(root.c_str(), 0755);
  }
  for (const std::string& folder : os::FoldersIn(root)) {
    GPS_CHECK(!testing::Contains(folder, ".new"));
  }
  GPS_CHECK_EQ(Binaries("/r"), std::string("/r/.bin"));

  {  // building: what state a folder is in
    const std::string own = tmp.path() + "/building";
    Store s(own);
    GPS_CHECK(
        !s.Add(spec("el"), {{"el.cpp", "code"}, {"CMakeLists.txt", "make"}}));
    auto put = [&](const std::string& path, const std::string& text) {
      GPS_CHECK(!os::WriteFileAtomic(own + "/" + path, text));
    };
    auto is = [&](State state, Installed installed) {
      const auto e = s.Find("el");
      const bool ok = e && e->state == state && e->installed == installed;
      if (e && !ok) {
        std::printf("   is: %s, %s\n", Name(e->state), Name(e->installed));
      }
      return ok;
    };
    const std::string not_yet = "Build el before installing it.",
                      first = s.Fingerprint("el");
    GPS_CHECK(first.size() == 16 && s.Fingerprint("none").empty());
    GPS_CHECK(is(State::kNeedsBuild, Installed::kNo));
    GPS_CHECK_EQ(s.Publish("el").value_or(""), not_yet);

    // what is a source and what is not
    put("el/build/x.o", "1"), put("el/.git/HEAD", "1"), put("el/.hidden", "1");
    GPS_CHECK_EQ(s.Fingerprint("el"), first);
    put("el/sub/build/x.h", "1");
    const std::string second = s.Fingerprint("el");
    GPS_CHECK(second != first);
    put("el/sub/build/x.h", "2");
    GPS_CHECK(s.Fingerprint("el") != second);
    put("el/sub/build/x.h", "1");
    GPS_CHECK_EQ(s.Fingerprint("el"), second);

    // a module that was built but not verified is not installed
    put("el/build/libgstel.so", "module 1");
    GPS_CHECK(s.BuiltModule("el") == own + "/el/build/libgstel.so" &&
              is(State::kNeedsBuild, Installed::kNo));
    GPS_CHECK_EQ(s.Publish("el").value_or(""), not_yet);
    GPS_CHECK(!s.Record("el", {"", "", "it broke", "out"}));
    GPS_CHECK(is(State::kFailed, Installed::kNo) &&
              s.Find("el")->error == "it broke");
    GPS_CHECK_EQ(s.Publish("el").value_or(""), not_yet);

    GPS_CHECK(!s.Record("el", {second, s.ModuleHash("el"), "",
                               std::string(300 * 1024, 'x') + "end"}));
    GPS_CHECK_EQ(s.Fingerprint("el"), second);  // the record is no source
    const auto record =
        json::Parse(os::ReadFile(own + "/el/.build-status.json").value_or(""));
    GPS_CHECK(record && record->Find("output")->text.size() == 256 * 1024 &&
              record->Find("output")->text.substr(256 * 1024 - 3) == "end");
    GPS_CHECK(is(State::kBuilt, Installed::kNo));
    GPS_CHECK(!s.Publish("el"));
    const std::string module = own + "/.bin/libgstel.so";
    GPS_CHECK(is(State::kBuilt, Installed::kCurrent) &&
              os::ReadFile(module) == std::string("module 1"));

    put("el/build/libgstel.so",
        "other!!!");  // built by hand: not what was verified
    GPS_CHECK(is(State::kOutdated, Installed::kCurrent));
    GPS_CHECK_EQ(s.Publish("el").value_or(""), not_yet);
    put("el/build/libgstel.so", "module 1");
    put("el/el.cpp", "code 2");
    GPS_CHECK(is(State::kOutdated, Installed::kCurrent));
    GPS_CHECK_EQ(s.Publish("el").value_or(""), not_yet);

    // a new module: who has the old one open keeps it, and its second is always
    // a later one
    put("el/build/libgstel.so", "module 2");
    GPS_CHECK(
        !s.Record("el", {s.Fingerprint("el"), s.ModuleHash("el"), "", ""}));
    GPS_CHECK(is(State::kBuilt, Installed::kOld));
    std::ifstream open(module);
    const std::int64_t ahead = os::WrittenAt(module) + 1000;
    os::SetWrittenAt(module, ahead);
    GPS_CHECK(!s.Publish("el") && is(State::kBuilt, Installed::kCurrent));
    GPS_CHECK_EQ(os::WrittenAt(module), ahead + 1);
    std::string old;
    std::getline(open, old);
    GPS_CHECK(old == "module 1" &&
              os::ReadFile(module) == std::string("module 2"));

    // An older record knows no module: built, but not as far as this one can
    // tell
    put("el/.build-status.json", "{\"fingerprint\": \"" + std::string(64, 'a') +
                                     "\", \"error\": \"\", \"output\": \"\"}");
    GPS_CHECK(is(State::kOutdated, Installed::kOld));
    put("el/.build-status.json", "not json");
    GPS_CHECK(is(State::kNeedsBuild, Installed::kOld));
    // removed: the sources to the trash, the installed module gone
    const std::string trash = tmp.path() + "/trash";
    GPS_CHECK(!s.Remove("el", trash));
    GPS_CHECK(!s.Find("el") && !os::Exists(module) &&
              os::ReadFile(trash + "/files/el/el.cpp").has_value());
    GPS_CHECK(s.Remove("el", trash).value_or("") ==
              "there is no custom element el");
  }
  {  // from elsewhere
    const std::string own = tmp.path() + "/bringing",
                      from = tmp.path() + "/from";
    Store s(own), other(from);
    GPS_CHECK(
        !other.Add(spec("el"), {{"el.cpp", "code"},
                                {"CMakeLists.txt", "make"},
                                {"sub/a.h", "h"},
                                {"build/x.o", "o"},
                                {".build-status.json", "{\"error\":\"x\"}"}}));
    const auto there = s.DefinitionIn(from + "/el");
    GPS_CHECK(std::holds_alternative<Spec>(there));
    GPS_CHECK(!s.AddFolder(std::get<Spec>(there), from + "/el"));
    GPS_CHECK(s.Text("el", "el.cpp") == std::string("code") &&
              s.Text("el", "sub/a.h") == std::string("h"));
    GPS_CHECK(!os::Exists(own + "/el/build") &&
              s.Find("el")->state ==
                  State::kNeedsBuild);  // not its build, nor what came of it
    GPS_CHECK_EQ(s.AddFolder(std::get<Spec>(there), from + "/el").value_or(""),
                 std::string("The factory ID el is already in use."));

    auto why = [&](const std::string& folder) {
      const auto r = s.DefinitionIn(folder);
      return std::holds_alternative<std::string>(r) ? std::get<std::string>(r)
                                                    : "";
    };
    GPS_CHECK_EQ(why(from + "/none"),
                 "cannot read " + from + "/none/plugin.json");
    os::Remove(from + "/el/el.cpp");
    GPS_CHECK(
        testing::Contains(why(from + "/el"), "Choose a plugin source folder"));
    GPS_CHECK(!other.Add(spec("linked"),
                         {{"linked.cpp", "code"}, {"CMakeLists.txt", "make"}}));
    GPS_CHECK(symlink("/etc/passwd", (from + "/linked/extra").c_str()) == 0);
    GPS_CHECK(testing::Contains(
        s.AddFolder(std::get<Spec>(s.DefinitionIn(from + "/linked")),
                    from + "/linked")
            .value_or(""),
        "require regular files: " + from + "/linked/extra"));
    GPS_CHECK(!os::Exists(own + "/linked"));

    // a module with two factories: both or none
    const std::string module = tmp.path() + "/libgsttwo.so";
    GPS_CHECK(!os::WriteFileAtomic(module, "two"));
    GPS_CHECK(s.AddModule({spec("one"), spec("el")}, module).value_or("") ==
              "The factory ID el is already in use.");
    GPS_CHECK(!os::Exists(own + "/one") &&
              !os::Exists(own + "/.bin/libgsttwo.so"));
    GPS_CHECK(!s.AddModule({spec("one"), spec("two")}, module));
    for (const char* id : {"one", "two"}) {
      const auto e = s.Find(id);
      GPS_CHECK(e && e->binary_only && e->module == "libgsttwo.so" &&
                e->source.empty() && e->state == State::kBuilt &&
                e->installed == Installed::kCurrent);
    }
    GPS_CHECK(os::ReadFile(own + "/.bin/libgsttwo.so") == std::string("two"));
    GPS_CHECK_EQ(s.ModuleProblem(module).value_or(""),
                 std::string("A module named libgsttwo.so already exists."));
    GPS_CHECK_EQ(
        s.ModuleProblem("/x/two.so").value_or(""),
        std::string("Choose a GStreamer module named libgst<name>.so."));
    os::Remove(own + "/.bin/libgsttwo.so");
    GPS_CHECK(s.Find("one")->state == State::kNeedsBuild &&
              s.ModuleProblem(module));  // its elements still have the name
    GPS_CHECK_EQ(
        s.AddModule({spec("x")}, tmp.path() + "/libgstnone.so").value_or(""),
        "cannot read " + tmp.path() + "/libgstnone.so");
  }
  return testing::Finish("store_test");
}
