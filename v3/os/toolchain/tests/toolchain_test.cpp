// toolchain_test.cpp – os.toolchain: how a build ends, with stand-ins for cmake and pkg-config; the compiler's lines.
// A real build is tested on gps-element.
#include "os/toolchain/toolchain.h"

#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>

#include "os/files/files.h"
#include "testing/check.h"

using namespace gps;
using End = os::BuildResult::End;
using gps::testing::contains;

namespace {

void script(const std::string& path, const std::string& body) {
    std::ofstream(path) << "#!/bin/sh\n" << body;
    chmod(path.c_str(), 0755);
}

}  // namespace

int main() {
    os::TempFolder tmp("gps-v3-toolchain");
    const std::string tools = tmp.path() + "/bin", said = tmp.path() + "/said", folder = tmp.path() + "/build";
    mkdir(tools.c_str(), 0755);
    mkdir(folder.c_str(), 0755);
    setenv("PATH", tools.c_str(), 1);
    const os::CMakeBuild project{"/src dir", folder, {{"X_DIR", "/x y"}}, {"one", "two"}};
    std::vector<std::string> lines;
    auto hear = [&](const std::string& l) { lines.push_back(l); };
    auto build = [&] {
        lines.clear();
        return os::build(project, hear, {});
    };
    auto has = [&](const std::string& line) {
        for (const std::string& l : lines)
            if (l == line) return true;
        return false;
    };

    // a program that is missing is named, one after another
    CHECK(build().end == End::MissingTool && has("cmake was not found"));
    script(tools + "/cmake", "echo \"cmake $LC_ALL\"; for a; do echo \"<$a>\" >> " + said + "; done\n");
    CHECK(build().end == End::MissingTool && has("pkg-config was not found"));
    script(tools + "/pkg-config", "echo no package 'two' >&2; exit 1\n");
    CHECK(build().end == End::MissingTool && has("c++ was not found"));
    script(tools + "/c++", "");

    CHECK(build().end == End::MissingPackages && has("no package two") && has("$ " + tools + "/pkg-config --exists --print-errors one two"));
    CHECK(!os::exists(said));  // and cmake was not started
    script(tools + "/pkg-config", "exit 0\n");

    auto r = build();
    CHECK(r.end == End::Ok && r.diagnostics.empty() && has("cmake C"));
    const std::string configure = "<-S>\n</src dir>\n<-B>\n<" + folder + ">\n<-DCMAKE_BUILD_TYPE=RelWithDebInfo>\n<-DX_DIR=/x y>\n";
    const std::string compile = "<--build>\n<" + folder + ">\n<--parallel>\n<4>\n";
    CHECK_EQ(os::readFile(said).value_or(""), configure + "<-G>\n<Unix Makefiles>\n" + compile);
    script(tools + "/ninja", "");
    unlink(said.c_str());
    build();
    CHECK(contains(os::readFile(said).value_or(""), "<-G>\n<Ninja>\n"));
    std::ofstream(folder + "/CMakeCache.txt") << "x";
    unlink(said.c_str());
    build();
    CHECK_EQ(os::readFile(said).value_or(""), configure + compile);  // the folder has its generator

    script(tools + "/cmake", "[ \"$1\" = --build ] || { echo bad; exit 1; }\n");
    CHECK(build().end == End::ConfigureFailed && has("bad"));
    script(tools + "/cmake", "[ \"$1\" = --build ] || exit 0\nprintf 'a.cpp:3:5: error: no\\r\\na.cpp:4: warning: hm'; exit 2\n");
    r = build();
    CHECK(r.end == End::CompileFailed && has("a.cpp:3:5: error: no") && has("a.cpp:4: warning: hm") && r.diagnostics.size() == 2);
    script(tools + "/cmake", "kill -SEGV $$\n");
    CHECK(build().end == End::ConfigureFailed);
    script(tools + "/cmake", "");
    chmod((tools + "/cmake").c_str(), 0755);
    std::ofstream(tools + "/cmake") << "#!/nonexistent/sh\n";
    CHECK(build().end == End::ConfigureFailed && has("No such file or directory"));

    {   // stopped: everything it started ends too, also what ignores SIGTERM
        const std::string pids = tmp.path() + "/pids";
        script(tools + "/cmake", "echo begun\n/bin/sh -c \"trap '' TERM; echo \\$\\$ >> " + pids + "; /bin/sleep 30 & echo \\$! >> " + pids + "; wait; /bin/sleep 30\" &\nwait\n");
        const auto begin = std::chrono::steady_clock::now();
        lines.clear();
        r = os::build(project, hear, [&] { return std::count(lines.begin(), lines.end(), "begun") > 0 && os::readFile(pids).value_or("").size() > 8; });
        const auto took = std::chrono::steady_clock::now() - begin;
        CHECK(r.end == End::Stopped);
        CHECK(took < std::chrono::seconds(5));
        std::ifstream all(pids);
        int count = 0;
        for (pid_t pid; all >> pid; ++count) {
            bool gone = false;
            for (int i = 0; i < 50 && !(gone = kill(pid, 0) != 0); ++i) usleep(20'000);
            CHECK(gone);
        }
        CHECK_EQ(count, 2);
    }
    {   // something left running does not keep the build from ending
        script(tools + "/cmake", "/bin/sleep 3 &\nexit 0\n");
        const auto begin = std::chrono::steady_clock::now();
        CHECK(build().end == End::Ok);
        CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(2));
    }
    {   // the compiler's lines
        const auto all = os::diagnosticsOf("/a b/c.cpp:12:3: error: expected ';' before '}'\n"
                                           "x.h:7: fatal error: y.h: No such file \n"
                                           "C:1:2:3: note: odd\n"
                                           "x.cpp: In function 'int main()':\n"
                                           "x.cpp:1:2:error: no space\nx.cpp:1:2: erroneous: x\n: 1: error: x\nCMake Error at CMakeLists.txt:3 (x):\n"
                                           "x.cpp:9:1: warning: a: b:3:4: error: c");
        CHECK_EQ(all.size(), size_t(4));
        if (all.size() == 4) {
            CHECK(all[0].file == "/a b/c.cpp" && all[0].line == 12 && all[0].column == 3 && all[0].severity == "error" && all[0].message == "expected ';' before '}'");
            CHECK(all[1].file == "x.h" && all[1].line == 7 && all[1].column == 0 && all[1].severity == "fatal error" && all[1].message == "y.h: No such file");
            CHECK(all[2].file == "C:1" && all[2].line == 2 && all[2].column == 3);
            CHECK(all[3].severity == "warning" && all[3].message == "a: b:3:4: error: c");
        }
        os::diagnosticsOf("x.cpp:1:1: error: " + std::string(5'000'000, 'x'));  // no limit on a line's length
    }
    return testing::finish("toolchain_test");
}
