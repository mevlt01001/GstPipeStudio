// files_test.cpp – readFile reads bytes whole and says when it cannot; names and paths; temporary folders.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

int main() {
    char path[] = "/tmp/gps-v3-files-XXXXXX";
    const int fd = mkstemp(path);
    const std::string bytes("a\0b\nc", 5);
    CHECK(fd >= 0 && write(fd, bytes.data(), bytes.size()) == 5);
    close(fd);
    CHECK(gps::os::readFile(path) == bytes);
    std::remove(path);
    CHECK(!gps::os::readFile(path));
    CHECK_EQ(gps::os::safeName("my cam/1:a.b-c_d"), std::string("my_cam_1_a.b-c_d"));
    CHECK_EQ(gps::os::folderOf("a/b/c.conf"), std::string("a/b"));
    CHECK_EQ(gps::os::folderOf("c.conf"), std::string("."));
    CHECK_EQ(gps::os::folderOf("/c.conf"), std::string("/"));
    CHECK((gps::os::pathList("a::b:") == std::vector<std::string>{"a", "b"}));
    CHECK(gps::os::pathList("").empty());
    {
        gps::os::TempFolder t("gps-v3-files");
        for (const char* n : {"b.conf", "a.conf", ".conf", "notes.txt"}) std::fclose(std::fopen((t.path() + "/" + n).c_str(), "w"));
        mkdir((t.path() + "/dir.conf").c_str(), 0700);
        CHECK((gps::os::filesIn(t.path(), ".conf") == std::vector<std::string>{t.path() + "/a.conf", t.path() + "/b.conf"}));
        CHECK(gps::os::filesIn(t.path() + "/missing", ".conf").empty());
    }
    std::string made;
    {
        gps::os::TempFolder t("gps-v3-files");
        made = t.path();
        CHECK(!made.empty() && gps::os::folderOf(made + "/x") == made);
        std::FILE* f = std::fopen((made + "/inner.txt").c_str(), "w");
        CHECK(f != nullptr);
        if (f) std::fclose(f);
    }
    CHECK(!gps::os::readFile(made + "/inner.txt") && access(made.c_str(), F_OK) != 0);  // gone, with what was in it
    return gps::testing::finish("files_test");
}
