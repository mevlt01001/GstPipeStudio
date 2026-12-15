// files_test.cc – readFile reads bytes whole and says when it cannot; names and
// paths; temporary folders.
// SPDX-License-Identifier: MIT
#include "os/files/files.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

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
  CHECK_EQ(gps::os::safeName("my cam/1:a.b-c_d"),
           std::string("my_cam_1_a.b-c_d"));
  CHECK_EQ(gps::os::folderOf("a/b/c.conf"), std::string("a/b"));
  CHECK_EQ(gps::os::folderOf("c.conf"), std::string("."));
  CHECK_EQ(gps::os::folderOf("/c.conf"), std::string("/"));
  CHECK((gps::os::pathList("a::b:") == std::vector<std::string>{"a", "b"}));
  CHECK(gps::os::pathList("").empty());
  {
    gps::os::TempFolder t("gps-v3-files");
    for (const char* n : {"b.conf", "a.conf", ".conf", "notes.txt"})
      std::fclose(std::fopen((t.path() + "/" + n).c_str(), "w"));
    mkdir((t.path() + "/dir.conf").c_str(), 0700);
    CHECK(
        (gps::os::filesIn(t.path(), ".conf") ==
         std::vector<std::string>{t.path() + "/a.conf", t.path() + "/b.conf"}));
    CHECK(gps::os::filesIn(t.path() + "/missing", ".conf").empty());
  }
  {
    gps::os::TempFolder t("gps-v3-files");
    const std::string file = t.path() + "/new/deep/a.conf",
                      link = t.path() + "/link.conf";
    CHECK(!gps::os::writeFileAtomic(
        file, std::string("one\0two", 7)));  // the folders are made
    CHECK(gps::os::readFile(file) == std::string("one\0two", 7));
    chmod(file.c_str(), 0640);
    CHECK(symlink(file.c_str(), link.c_str()) == 0);
    CHECK(!gps::os::writeFileAtomic(
        link,
        "through"));  // what the link points at is replaced, the link stays
    CHECK(gps::os::readFile(file) == std::string("through"));
    struct stat s{};
    CHECK(lstat(link.c_str(), &s) == 0 && S_ISLNK(s.st_mode));
    CHECK(stat(file.c_str(), &s) == 0 && (s.st_mode & 0777) == 0640);
    CHECK_EQ(gps::os::filesIn(t.path() + "/new/deep", "").size(),
             size_t(1));  // no temporary file is left
    for (const std::string& bad :
         {t.path() + "/link.conf/x.conf",
          t.path() + "/new"}) {  // a file as folder; a folder
      const auto why = gps::os::writeFileAtomic(bad, "x");
      CHECK(why && why->rfind("cannot write " + bad + ": ", 0) == 0);
    }
    CHECK_EQ(gps::os::filesIn(t.path(), "").size(),
             size_t(1));  // only what the link shows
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
  CHECK(!gps::os::readFile(made + "/inner.txt") &&
        access(made.c_str(), F_OK) != 0);  // gone, with what was in it
  {  // a folder made beside its place, then put there
    gps::os::TempFolder t("gps-v3-files");
    const std::string root = t.path() + "/not/yet", place = root + "/b";
    std::string left;
    {
      gps::os::TempFolder made(".new", root), lost(".new", root);
      CHECK(!made.path().empty() && gps::os::folderOf(made.path()) == root);
      left = lost.path();
      CHECK(!gps::os::writeFileAtomic(made.path() + "/f", "x"));
      CHECK(!made.keepAs(place) && made.path().empty());
      CHECK(lost.keepAs(place).value_or("") ==
            "cannot make " + place + ": File exists");
    }
    CHECK(gps::os::readFile(place + "/f") == std::string("x") &&
          !gps::os::exists(left));
    CHECK(!gps::os::writeFileAtomic(root + "/a/f", "x") &&
          !gps::os::writeFileAtomic(root + "/.hidden/f", "x"));
    CHECK(symlink("b", (root + "/link").c_str()) == 0 &&
          symlink("nothing", (root + "/broken").c_str()) == 0);
    CHECK(gps::os::foldersIn(root) ==
          std::vector<std::string>({root + "/a", root + "/b"}));
    CHECK(gps::os::foldersIn(root + "/none").empty());
    CHECK(gps::os::exists(root + "/broken") &&
          !gps::os::exists(root + "/none"));
    CHECK_EQ(gps::os::absolutePath(""), std::string());
    CHECK(gps::os::isFolder(root) && gps::os::isFolder(root + "/link") &&
          !gps::os::isFolder(place + "/f") &&
          !gps::os::isFolder(root + "/none"));

    // what is in it, copying and removing
    CHECK(!gps::os::copyFile(place + "/f", root + "/a/deep/g") &&
          gps::os::readFile(root + "/a/deep/g") == std::string("x"));
    const auto tree = gps::os::treeOf(root);
    CHECK(tree &&
          tree->files == std::vector<std::string>({"a/deep/g", "a/f", "b/f"}) &&
          tree->links == std::vector<std::string>({"broken", "link"}));
    CHECK(!gps::os::treeOf(root + "/none"));
    if (geteuid() != 0) {  // half of it would be taken for all of it
      chmod((root + "/a/deep").c_str(), 0);
      CHECK(!gps::os::treeOf(root));
      chmod((root + "/a/deep").c_str(), 0755);
    }
    chmod((place + "/f").c_str(), 0750);
    struct stat s{};
    CHECK(!gps::os::copyFile(place + "/f", root + "/h") &&
          stat((root + "/h").c_str(), &s) == 0 && (s.st_mode & 0777) == 0750);
    {  // over a file somebody reads: that one is not changed, the new one has
       // the mode of what was copied
      std::FILE* old = std::fopen((place + "/f").c_str(), "r");
      CHECK(!gps::os::writeFileAtomic(root + "/new", "new") &&
            chmod((root + "/new").c_str(), 0640) == 0);
      CHECK(!gps::os::copyFile(root + "/new", place + "/f") &&
            gps::os::readFile(place + "/f") == std::string("new"));
      CHECK(old && std::fgetc(old) == 'x' && std::fgetc(old) == EOF);
      if (old) std::fclose(old);
      CHECK(stat((place + "/f").c_str(), &s) == 0 &&
            (s.st_mode & 0777) == 0640);
      CHECK(!gps::os::readFile(root) &&
            gps::os::copyFile(root, root + "/i")
                    .value_or("")
                    .rfind("cannot copy ", 0) == 0);  // a folder
    }
    CHECK(gps::os::copyFile(root + "/none", root + "/i")
              .value_or("")
              .rfind("cannot copy " + root + "/none: ", 0) == 0);
    gps::os::setWrittenAt(place + "/f", 1234);
    CHECK(gps::os::writtenAt(place + "/f") == 1234 &&
          gps::os::writtenAt(root + "/none") == 0);
    gps::os::remove(root + "/link");  // the link, not what it points at
    gps::os::remove(root + "/a");
    gps::os::remove(root + "/none");
    CHECK(!gps::os::exists(root + "/link") && !gps::os::exists(root + "/a") &&
          gps::os::exists(place + "/f"));
  }
  {
    gps::os::TempFolder t("gps-files-make");
    CHECK(!gps::os::makeFolder(t.path() + "/a/b") &&
          gps::os::isFolder(t.path() + "/a/b") &&
          !gps::os::makeFolder(t.path() + "/a/b"));
    gps::os::writeFileAtomic(t.path() + "/f", "x");
    CHECK(gps::os::makeFolder(t.path() + "/f/g")
              .value_or("")
              .rfind("cannot make " + t.path() + "/f/g: ", 0) == 0);
  }
  CHECK_EQ(gps::os::absolutePath("/a/./b/../c//"), std::string("/a/c"));
  CHECK_EQ(gps::os::absolutePath("/"), std::string("/"));
  CHECK(gps::os::absolutePath("x").size() > 2 &&
        gps::os::absolutePath("x")[0] == '/');
  return gps::testing::finish("files_test");
}
