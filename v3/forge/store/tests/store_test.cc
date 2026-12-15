// store_test.cc – forge.store: what is an element and what is not, making one,
// and that a failed change changes nothing.
// SPDX-License-Identifier: MIT
#include "forge/store/store.h"

#include <sys/stat.h>
#include <unistd.h>

#include <fstream>

#include "json/json.h"
#include "os/files/files.h"
#include "testing/check.h"

using namespace gps;
using namespace gps::forge;

namespace {

Spec spec(const std::string& id) {
  Spec s;
  s.id = id;
  s.longName = "Element " + id;
  s.ports = {Port{}};
  s.ports[0].name = "sink";
  return s;
}

std::string ids(const Store& store) {
  std::string out;
  for (const Entry& e : store.list()) out += e.spec.id + " ";
  return out;
}

}  // namespace

int main() {
  os::TempFolder tmp("gps-v3-store");
  const std::string root = tmp.path() + "/plugins";
  Store store(root);
  CHECK(store.list().empty() && !os::exists(root));  // looking makes nothing

  CHECK(!store.add(spec("zoom"),
                   {{"zoom.cpp", "code"}, {"CMakeLists.txt", "make"}}));
  CHECK(!store.add(spec("blur"), {{"blur.cpp", "b"}}));
  CHECK_EQ(ids(store), std::string("blur zoom "));
  const auto zoom = store.find("zoom");
  CHECK(zoom && zoom->spec.longName == "Element zoom" &&
        zoom->folder == root + "/zoom" &&
        zoom->source == root + "/zoom/zoom.cpp" &&
        zoom->module == "libgstzoom.so" && !zoom->binaryOnly);
  CHECK(store.text("zoom", "zoom.cpp") == std::string("code") &&
        !store.text("zoom", "none"));
  CHECK(testing::contains(store.text("zoom", "plugin.json").value_or(""),
                          "\n    \"id\": \"zoom\",\n"));  // for people to read
  CHECK(!store.find("none") && !store.find("../plugins/zoom"));

  CHECK_EQ(store.add(spec("zoom"), {}).value_or(""),
           std::string("The factory ID zoom is already in use."));
  auto write = [&](const std::string& path, const std::string& text) {
    CHECK(!os::writeFileAtomic(root + "/" + path, text));
  };
  const std::string manifest = *store.text("zoom", "plugin.json");
  auto manifestOf = [&](const std::string& id, const std::string& more) {
    std::string text = manifest;
    text.replace(text.find("\"zoom\""), 6, "\"" + id + "\"" + more);
    return text;
  };
  // what is no element
  write("broken/plugin.json", "{");
  write("empty/notes.txt", "");
  write("other_name/plugin.json", manifest);
  write(".hidden/plugin.json", manifestOf("hidden", ""));
  write("unknown/plugin.json", manifestOf("unknown", ",\"what\":1"));
  write("escape/plugin.json", manifestOf("escape", ",\"module\":\"../x.so\""));
  write("loose", "a file");
  CHECK(symlink("zoom", (root + "/link").c_str()) == 0);
  CHECK_EQ(ids(store), std::string("blur zoom "));
  CHECK_EQ(
      store.add(spec("empty"), {}).value_or(""),
      std::string(
          "The factory ID empty is already in use."));  // a folder of that name

  // a module that came without its source, and takes a name
  write("imported/plugin.json",
        manifestOf("imported",
                   ",\"binaryOnly\":true,\"module\":\"libgstshared.so\""));
  const auto imported = store.find("imported");
  CHECK(imported && imported->binaryOnly &&
        imported->module == "libgstshared.so" && imported->source.empty());
  CHECK_EQ(store.add(spec("shared"), {}).value_or(""),
           std::string("The module name libgstshared.so is already in use."));
  CHECK(!os::exists(root + "/shared"));

  // a change: all of it or nothing
  Spec next = spec("zoom");
  next.longName = "Zoom 2";
  CHECK(!store.replace(next,
                       {{"zoom.cpp", "code 2"}, {"CMakeLists.txt", "make 2"}}));
  CHECK(store.find("zoom")->spec.longName == "Zoom 2" &&
        store.text("zoom", "zoom.cpp") == std::string("code 2"));
  next.longName = "Zoom 3";
  CHECK(testing::contains(
      store.replace(next, {{"zoom.cpp", "code 3"}, {"missing.txt", "x"}})
          .value_or(""),
      "missing.txt"));
  CHECK(store.find("zoom")->spec.longName == "Zoom 2" &&
        store.text("zoom", "zoom.cpp") == std::string("code 2") &&
        store.text("zoom", "CMakeLists.txt") == std::string("make 2"));

  if (geteuid() != 0) {  // a folder that cannot be written in: said, and
                         // nothing half made is left
    chmod(root.c_str(), 0555);
    CHECK(store.add(spec("late"), {}).has_value());
    chmod(root.c_str(), 0755);
  }
  for (const std::string& folder : os::foldersIn(root))
    CHECK(!testing::contains(folder, ".new"));
  CHECK_EQ(binaries("/r"), std::string("/r/.bin"));

  {  // building: what state a folder is in
    const std::string own = tmp.path() + "/building";
    Store s(own);
    CHECK(!s.add(spec("el"), {{"el.cpp", "code"}, {"CMakeLists.txt", "make"}}));
    auto put = [&](const std::string& path, const std::string& text) {
      CHECK(!os::writeFileAtomic(own + "/" + path, text));
    };
    auto is = [&](State state, Installed installed) {
      const auto e = s.find("el");
      const bool ok = e && e->state == state && e->installed == installed;
      if (e && !ok)
        std::printf("   is: %s, %s\n", name(e->state), name(e->installed));
      return ok;
    };
    const std::string notYet = "Build el before installing it.",
                      first = s.fingerprint("el");
    CHECK(first.size() == 16 && s.fingerprint("none").empty());
    CHECK(is(State::NeedsBuild, Installed::No));
    CHECK_EQ(s.publish("el").value_or(""), notYet);

    // what is a source and what is not
    put("el/build/x.o", "1"), put("el/.git/HEAD", "1"), put("el/.hidden", "1");
    CHECK_EQ(s.fingerprint("el"), first);
    put("el/sub/build/x.h", "1");
    const std::string second = s.fingerprint("el");
    CHECK(second != first);
    put("el/sub/build/x.h", "2");
    CHECK(s.fingerprint("el") != second);
    put("el/sub/build/x.h", "1");
    CHECK_EQ(s.fingerprint("el"), second);

    // a module that was built but not verified is not installed
    put("el/build/libgstel.so", "module 1");
    CHECK(s.builtModule("el") == own + "/el/build/libgstel.so" &&
          is(State::NeedsBuild, Installed::No));
    CHECK_EQ(s.publish("el").value_or(""), notYet);
    CHECK(!s.record("el", {"", "", "it broke", "out"}));
    CHECK(is(State::Failed, Installed::No) &&
          s.find("el")->error == "it broke");
    CHECK_EQ(s.publish("el").value_or(""), notYet);

    CHECK(!s.record("el", {second, s.moduleHash("el"), "",
                           std::string(300 * 1024, 'x') + "end"}));
    CHECK_EQ(s.fingerprint("el"), second);  // the record is no source
    const auto record =
        json::parse(os::readFile(own + "/el/.build-status.json").value_or(""));
    CHECK(record && record->find("output")->text.size() == 256 * 1024 &&
          record->find("output")->text.substr(256 * 1024 - 3) == "end");
    CHECK(is(State::Built, Installed::No));
    CHECK(!s.publish("el"));
    const std::string module = own + "/.bin/libgstel.so";
    CHECK(is(State::Built, Installed::Current) &&
          os::readFile(module) == std::string("module 1"));

    put("el/build/libgstel.so",
        "other!!!");  // built by hand: not what was verified
    CHECK(is(State::Outdated, Installed::Current));
    CHECK_EQ(s.publish("el").value_or(""), notYet);
    put("el/build/libgstel.so", "module 1");
    put("el/el.cpp", "code 2");
    CHECK(is(State::Outdated, Installed::Current));
    CHECK_EQ(s.publish("el").value_or(""), notYet);

    // a new module: who has the old one open keeps it, and its second is always
    // a later one
    put("el/build/libgstel.so", "module 2");
    CHECK(!s.record("el", {s.fingerprint("el"), s.moduleHash("el"), "", ""}));
    CHECK(is(State::Built, Installed::Old));
    std::ifstream open(module);
    const long ahead = os::writtenAt(module) + 1000;
    os::setWrittenAt(module, ahead);
    CHECK(!s.publish("el") && is(State::Built, Installed::Current));
    CHECK_EQ(os::writtenAt(module), ahead + 1);
    std::string old;
    std::getline(open, old);
    CHECK(old == "module 1" && os::readFile(module) == std::string("module 2"));

    // v2's record knows no module: built, but not as far as this one can tell
    put("el/.build-status.json", "{\"fingerprint\": \"" + std::string(64, 'a') +
                                     "\", \"error\": \"\", \"output\": \"\"}");
    CHECK(is(State::Outdated, Installed::Old));
    put("el/.build-status.json", "not json");
    CHECK(is(State::NeedsBuild, Installed::Old));
  }
  {  // from elsewhere
    const std::string own = tmp.path() + "/bringing",
                      from = tmp.path() + "/from";
    Store s(own), other(from);
    CHECK(
        !other.add(spec("el"), {{"el.cpp", "code"},
                                {"CMakeLists.txt", "make"},
                                {"sub/a.h", "h"},
                                {"build/x.o", "o"},
                                {".build-status.json", "{\"error\":\"x\"}"}}));
    const auto there = s.definitionIn(from + "/el");
    CHECK(std::holds_alternative<Spec>(there));
    CHECK(!s.addFolder(std::get<Spec>(there), from + "/el"));
    CHECK(s.text("el", "el.cpp") == std::string("code") &&
          s.text("el", "sub/a.h") == std::string("h"));
    CHECK(!os::exists(own + "/el/build") &&
          s.find("el")->state ==
              State::NeedsBuild);  // not its build, nor what came of it
    CHECK_EQ(s.addFolder(std::get<Spec>(there), from + "/el").value_or(""),
             std::string("The factory ID el is already in use."));

    auto why = [&](const std::string& folder) {
      const auto r = s.definitionIn(folder);
      return std::holds_alternative<std::string>(r) ? std::get<std::string>(r)
                                                    : "";
    };
    CHECK_EQ(why(from + "/none"), "cannot read " + from + "/none/plugin.json");
    os::remove(from + "/el/el.cpp");
    CHECK(
        testing::contains(why(from + "/el"), "Choose a plugin source folder"));
    CHECK(!other.add(spec("linked"),
                     {{"linked.cpp", "code"}, {"CMakeLists.txt", "make"}}));
    CHECK(symlink("/etc/passwd", (from + "/linked/extra").c_str()) == 0);
    CHECK(testing::contains(
        s.addFolder(std::get<Spec>(s.definitionIn(from + "/linked")),
                    from + "/linked")
            .value_or(""),
        "require regular files: " + from + "/linked/extra"));
    CHECK(!os::exists(own + "/linked"));

    // a module with two factories: both or none
    const std::string module = tmp.path() + "/libgsttwo.so";
    CHECK(!os::writeFileAtomic(module, "two"));
    CHECK(s.addModule({spec("one"), spec("el")}, module).value_or("") ==
          "The factory ID el is already in use.");
    CHECK(!os::exists(own + "/one") && !os::exists(own + "/.bin/libgsttwo.so"));
    CHECK(!s.addModule({spec("one"), spec("two")}, module));
    for (const char* id : {"one", "two"}) {
      const auto e = s.find(id);
      CHECK(e && e->binaryOnly && e->module == "libgsttwo.so" &&
            e->source.empty() && e->state == State::Built &&
            e->installed == Installed::Current);
    }
    CHECK(os::readFile(own + "/.bin/libgsttwo.so") == std::string("two"));
    CHECK_EQ(s.moduleProblem(module).value_or(""),
             std::string("A module named libgsttwo.so already exists."));
    CHECK_EQ(s.moduleProblem("/x/two.so").value_or(""),
             std::string("Choose a GStreamer module named libgst<name>.so."));
    os::remove(own + "/.bin/libgsttwo.so");
    CHECK(s.find("one")->state == State::NeedsBuild &&
          s.moduleProblem(module));  // its elements still have the name
    CHECK_EQ(
        s.addModule({spec("x")}, tmp.path() + "/libgstnone.so").value_or(""),
        "cannot read " + tmp.path() + "/libgstnone.so");
  }
  return testing::finish("store_test");
}
