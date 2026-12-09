// files_test.cpp – readFile reads bytes whole and says when it cannot.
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
    return gps::testing::finish("files_test");
}
