// files_test.cpp – readFile reads bytes whole and says when it cannot; names and paths.
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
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
    return gps::testing::finish("files_test");
}
