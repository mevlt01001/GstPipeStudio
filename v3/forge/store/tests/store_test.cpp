// store_test.cpp – forge.store: what is an element and what is not, making one, and that a failed change changes nothing.
#include "forge/store/store.h"

#include <sys/stat.h>
#include <unistd.h>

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

    CHECK(!store.add(spec("zoom"), {{"zoom.cpp", "code"}, {"CMakeLists.txt", "make"}}));
    CHECK(!store.add(spec("blur"), {{"blur.cpp", "b"}}));
    CHECK_EQ(ids(store), std::string("blur zoom "));
    const auto zoom = store.find("zoom");
    CHECK(zoom && zoom->spec.longName == "Element zoom" && zoom->folder == root + "/zoom" && zoom->source == root + "/zoom/zoom.cpp" &&
          zoom->module == "libgstzoom.so" && !zoom->binaryOnly);
    CHECK(store.text("zoom", "zoom.cpp") == std::string("code") && !store.text("zoom", "none"));
    CHECK(testing::contains(store.text("zoom", "plugin.json").value_or(""), "\n    \"id\": \"zoom\",\n"));  // for people to read
    CHECK(!store.find("none") && !store.find("../plugins/zoom"));

    CHECK_EQ(store.add(spec("zoom"), {}).value_or(""), std::string("The factory ID zoom is already in use."));
    auto write = [&](const std::string& path, const std::string& text) { CHECK(!os::writeFileAtomic(root + "/" + path, text)); };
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
    CHECK_EQ(store.add(spec("empty"), {}).value_or(""), std::string("The factory ID empty is already in use."));  // a folder of that name

    // a module that came without its source, and takes a name
    write("imported/plugin.json", manifestOf("imported", ",\"binaryOnly\":true,\"module\":\"libgstshared.so\""));
    const auto imported = store.find("imported");
    CHECK(imported && imported->binaryOnly && imported->module == "libgstshared.so" && imported->source.empty());
    CHECK_EQ(store.add(spec("shared"), {}).value_or(""), std::string("The module name libgstshared.so is already in use."));
    CHECK(!os::exists(root + "/shared"));

    // a change: all of it or nothing
    Spec next = spec("zoom");
    next.longName = "Zoom 2";
    CHECK(!store.replace(next, {{"zoom.cpp", "code 2"}, {"CMakeLists.txt", "make 2"}}));
    CHECK(store.find("zoom")->spec.longName == "Zoom 2" && store.text("zoom", "zoom.cpp") == std::string("code 2"));
    next.longName = "Zoom 3";
    CHECK(testing::contains(store.replace(next, {{"zoom.cpp", "code 3"}, {"missing.txt", "x"}}).value_or(""), "missing.txt"));
    CHECK(store.find("zoom")->spec.longName == "Zoom 2" && store.text("zoom", "zoom.cpp") == std::string("code 2") &&
          store.text("zoom", "CMakeLists.txt") == std::string("make 2"));

    if (geteuid() != 0) {  // a folder that cannot be written in: said, and nothing half made is left
        chmod(root.c_str(), 0555);
        CHECK(store.add(spec("late"), {}).has_value());
        chmod(root.c_str(), 0755);
    }
    for (const std::string& folder : os::foldersIn(root)) CHECK(!testing::contains(folder, ".new"));
    CHECK_EQ(binaries("/r"), std::string("/r/.bin"));
    return testing::finish("store_test");
}
