// files_test.cc – ReadFile reads bytes whole and says when it cannot; names and
// paths; temporary folders.
// SPDX-License-Identifier: MIT
#include "os/files/files.h"

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "testing/check.h"

int main() {
  char path[] = "/tmp/gps-files-XXXXXX";
  const int fd = mkstemp(path);
  const std::string bytes("a\0b\nc", 5);
  GPS_CHECK(fd >= 0 && write(fd, bytes.data(), bytes.size()) == 5);
  close(fd);
  GPS_CHECK(gps::os::ReadFile(path) == bytes);
  std::remove(path);
  GPS_CHECK(!gps::os::ReadFile(path));
  GPS_CHECK_EQ(gps::os::SafeName("my cam/1:a.b-c_d"),
               std::string("my_cam_1_a.b-c_d"));
  GPS_CHECK_EQ(gps::os::FolderOf("a/b/c.conf"), std::string("a/b"));
  GPS_CHECK_EQ(gps::os::FolderOf("c.conf"), std::string("."));
  GPS_CHECK_EQ(gps::os::FolderOf("/c.conf"), std::string("/"));
  GPS_CHECK((gps::os::PathList("a::b:") == std::vector<std::string>{"a", "b"}));
  GPS_CHECK(gps::os::PathList("").empty());
  {
    gps::os::TempFolder t("gps-files");
    for (const char* n : {"b.conf", "a.conf", ".conf", "notes.txt"}) {
      std::fclose(std::fopen((t.path() + "/" + n).c_str(), "w"));
    }
    mkdir((t.path() + "/dir.conf").c_str(), 0700);
    GPS_CHECK(
        (gps::os::FilesIn(t.path(), ".conf") ==
         std::vector<std::string>{t.path() + "/a.conf", t.path() + "/b.conf"}));
    GPS_CHECK(gps::os::FilesIn(t.path() + "/missing", ".conf").empty());
  }
  {
    gps::os::TempFolder t("gps-files");
    const std::string file = t.path() + "/new/deep/a.conf",
                      link = t.path() + "/link.conf";
    GPS_CHECK(!gps::os::WriteFileAtomic(
        file, std::string("one\0two", 7)));  // the folders are made
    GPS_CHECK(gps::os::ReadFile(file) == std::string("one\0two", 7));
    chmod(file.c_str(), 0640);
    GPS_CHECK(symlink(file.c_str(), link.c_str()) == 0);
    GPS_CHECK(!gps::os::WriteFileAtomic(
        link,
        "through"));  // what the link points at is replaced, the link stays
    GPS_CHECK(gps::os::ReadFile(file) == std::string("through"));
    struct stat s{};
    GPS_CHECK(lstat(link.c_str(), &s) == 0 && S_ISLNK(s.st_mode));
    GPS_CHECK(stat(file.c_str(), &s) == 0 && (s.st_mode & 0777) == 0640);
    GPS_CHECK_EQ(gps::os::FilesIn(t.path() + "/new/deep", "").size(),
                 size_t(1));  // no temporary file is left
    for (const std::string& bad :
         {t.path() + "/link.conf/x.conf",
          t.path() + "/new"}) {  // a file as folder; a folder
      const auto why = gps::os::WriteFileAtomic(bad, "x");
      GPS_CHECK(why && why->rfind("cannot write " + bad + ": ", 0) == 0);
    }
    GPS_CHECK_EQ(gps::os::FilesIn(t.path(), "").size(),
                 size_t(1));  // only what the link shows
  }
  std::string made;
  {
    gps::os::TempFolder t("gps-files");
    made = t.path();
    GPS_CHECK(!made.empty() && gps::os::FolderOf(made + "/x") == made);
    std::FILE* f = std::fopen((made + "/inner.txt").c_str(), "w");
    GPS_CHECK(f != nullptr);
    if (f) std::fclose(f);
  }
  GPS_CHECK(!gps::os::ReadFile(made + "/inner.txt") &&
            access(made.c_str(), F_OK) != 0);  // gone, with what was in it
  {  // a folder made beside its place, then put there
    gps::os::TempFolder t("gps-files");
    const std::string root = t.path() + "/not/yet", place = root + "/b";
    std::string left;
    {
      gps::os::TempFolder made(".new", root), lost(".new", root);
      GPS_CHECK(!made.path().empty() && gps::os::FolderOf(made.path()) == root);
      left = lost.path();
      GPS_CHECK(!gps::os::WriteFileAtomic(made.path() + "/f", "x"));
      GPS_CHECK(!made.KeepAs(place) && made.path().empty());
      GPS_CHECK(lost.KeepAs(place).value_or("") ==
                "cannot make " + place + ": File exists");
    }
    GPS_CHECK(gps::os::ReadFile(place + "/f") == std::string("x") &&
              !gps::os::Exists(left));
    GPS_CHECK(!gps::os::WriteFileAtomic(root + "/a/f", "x") &&
              !gps::os::WriteFileAtomic(root + "/.hidden/f", "x"));
    GPS_CHECK(symlink("b", (root + "/link").c_str()) == 0 &&
              symlink("nothing", (root + "/broken").c_str()) == 0);
    GPS_CHECK(gps::os::FoldersIn(root) ==
              std::vector<std::string>({root + "/a", root + "/b"}));
    GPS_CHECK(gps::os::FoldersIn(root + "/none").empty());
    GPS_CHECK(gps::os::Exists(root + "/broken") &&
              !gps::os::Exists(root + "/none"));
    GPS_CHECK_EQ(gps::os::AbsolutePath(""), std::string());
    GPS_CHECK_EQ(gps::os::AbsolutePath("/a//b/./c/../"), std::string("/a/b"));
    GPS_CHECK_EQ(gps::os::AbsolutePath("/../x/.."), std::string("/"));
    {
      char here[4096];
      GPS_CHECK(getcwd(here, sizeof here) != nullptr);
      GPS_CHECK_EQ(gps::os::AbsolutePath("."), std::string(here));
      GPS_CHECK_EQ(gps::os::AbsolutePath("x/y/.."), std::string(here) + "/x");
    }
    GPS_CHECK(
        std::get<std::int64_t>(gps::os::SizeOf(place + "/f")) == 1 &&
        std::get<std::string>(gps::os::SizeOf(root)) == "Is a directory" &&
        std::holds_alternative<std::string>(gps::os::SizeOf(root + "/none")));
    GPS_CHECK(gps::os::IsFolder(root) && gps::os::IsFolder(root + "/link") &&
              !gps::os::IsFolder(place + "/f") &&
              !gps::os::IsFolder(root + "/none"));

    // what is in it, copying and removing
    GPS_CHECK(!gps::os::CopyFile(place + "/f", root + "/a/deep/g") &&
              gps::os::ReadFile(root + "/a/deep/g") == std::string("x"));
    const auto tree = gps::os::TreeOf(root);
    GPS_CHECK(tree &&
              tree->files ==
                  std::vector<std::string>({"a/deep/g", "a/f", "b/f"}) &&
              tree->links == std::vector<std::string>({"broken", "link"}));
    GPS_CHECK(!gps::os::TreeOf(root + "/none"));
    if (geteuid() != 0) {  // half of it would be taken for all of it
      chmod((root + "/a/deep").c_str(), 0);
      GPS_CHECK(!gps::os::TreeOf(root));
      chmod((root + "/a/deep").c_str(), 0755);
    }
    chmod((place + "/f").c_str(), 0750);
    struct stat s{};
    GPS_CHECK(!gps::os::CopyFile(place + "/f", root + "/h") &&
              stat((root + "/h").c_str(), &s) == 0 &&
              (s.st_mode & 0777) == 0750);
    {  // over a file somebody reads: that one is not changed, the new one has
       // the mode of what was copied
      std::FILE* old = std::fopen((place + "/f").c_str(), "r");
      GPS_CHECK(!gps::os::WriteFileAtomic(root + "/new", "new") &&
                chmod((root + "/new").c_str(), 0640) == 0);
      GPS_CHECK(!gps::os::CopyFile(root + "/new", place + "/f") &&
                gps::os::ReadFile(place + "/f") == std::string("new"));
      GPS_CHECK(old && std::fgetc(old) == 'x' && std::fgetc(old) == EOF);
      if (old) std::fclose(old);
      GPS_CHECK(stat((place + "/f").c_str(), &s) == 0 &&
                (s.st_mode & 0777) == 0640);
      GPS_CHECK(!gps::os::ReadFile(root) &&
                gps::os::CopyFile(root, root + "/i")
                        .value_or("")
                        .rfind("cannot copy ", 0) == 0);  // a folder
    }
    GPS_CHECK(gps::os::CopyFile(root + "/none", root + "/i")
                  .value_or("")
                  .rfind("cannot copy " + root + "/none: ", 0) == 0);
    gps::os::SetWrittenAt(place + "/f", 1234);
    GPS_CHECK(gps::os::WrittenAt(place + "/f") == 1234 &&
              gps::os::WrittenAt(root + "/none") == 0);
    gps::os::Remove(root + "/link");  // the link, not what it points at
    gps::os::Remove(root + "/a");
    gps::os::Remove(root + "/none");
    GPS_CHECK(!gps::os::Exists(root + "/link") &&
              !gps::os::Exists(root + "/a") && gps::os::Exists(place + "/f"));
  }
  {
    gps::os::TempFolder t("gps-files-make");
    GPS_CHECK(!gps::os::MakeFolder(t.path() + "/a/b") &&
              gps::os::IsFolder(t.path() + "/a/b") &&
              !gps::os::MakeFolder(t.path() + "/a/b"));
    gps::os::WriteFileAtomic(t.path() + "/f", "x");
    GPS_CHECK(gps::os::MakeFolder(t.path() + "/f/g")
                  .value_or("")
                  .rfind("cannot make " + t.path() + "/f/g: ", 0) == 0);
  }
  {
    const gps::os::TempFolder t("gps-files-writable");
    const std::string in = t.path();
    GPS_CHECK(!gps::os::WhyNotWritable(in + "/new"));
    GPS_CHECK(!gps::os::Exists(in + "/new"));  // only looked at
    GPS_CHECK(!gps::os::WhyNotWritable(in + "/"));
    GPS_CHECK_EQ(gps::os::WhyNotWritable(in + "/no/new").value_or(""),
                 "there is no folder " + in + "/no");
    GPS_CHECK_EQ(gps::os::WhyNotWritable(in).value_or(""),
                 in + " is a folder: name a file in it");
    gps::os::WriteFileAtomic(in + "/kept", "x");
    chmod((in + "/kept").c_str(), 0400);
    if (geteuid() != 0) {  // root may write anywhere
      GPS_CHECK_EQ(gps::os::WhyNotWritable(in + "/kept").value_or(""),
                   in + "/kept cannot be written");
    }
  }
  GPS_CHECK_EQ(gps::os::AbsolutePath("/a/./b/../c//"), std::string("/a/c"));
  GPS_CHECK_EQ(gps::os::AbsolutePath("/"), std::string("/"));
  GPS_CHECK(gps::os::AbsolutePath("x").size() > 2 &&
            gps::os::AbsolutePath("x")[0] == '/');
  std::puts("-- to the trash: put where a file manager finds it");
  {
    const gps::os::TempFolder t("gps-trash");
    const std::string trash = t.path() + "/Trash";
    GPS_CHECK(!gps::os::WriteFileAtomic(t.path() + "/a b.conf", "x"));
    GPS_CHECK(!gps::os::MoveToTrash(t.path() + "/a b.conf", trash));
    GPS_CHECK(!gps::os::Exists(t.path() + "/a b.conf") &&
              gps::os::ReadFile(trash + "/files/a b.conf") == "x");
    const auto info = gps::os::ReadFile(trash + "/info/a b.conf.trashinfo");
    GPS_CHECK(info &&
              gps::testing::Contains(
                  *info, "[Trash Info]\nPath=" + t.path() + "/a%20b.conf") &&
              gps::testing::Contains(*info, "DeletionDate="));
    GPS_CHECK(!gps::os::WriteFileAtomic(t.path() + "/a b.conf", "y"));
    GPS_CHECK(!gps::os::MakeFolder(t.path() + "/dir"));
    GPS_CHECK(!gps::os::MoveToTrash(t.path() + "/a b.conf", trash) &&
              !gps::os::MoveToTrash(t.path() + "/dir", trash));
    GPS_CHECK(gps::os::ReadFile(trash + "/files/a b.conf.2") == "y" &&
              gps::os::IsFolder(trash + "/files/dir"));
    GPS_CHECK(gps::testing::Contains(
        gps::os::MoveToTrash(t.path() + "/none", trash).value_or(""),
        "nothing at"));
  }
  return gps::testing::Finish("files_test");
}
