// files.h – reading and writing files whole, the names and paths files are
// found by, and temporary folders.
// Secret: how files are read, written, named and held for a while.
// SPDX-License-Identifier: MIT
#ifndef GPS_OS_FILES_FILES_H_
#define GPS_OS_FILES_FILES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace gps::os {

// The file's bytes; nullopt when it cannot be read (missing, a folder, no
// permission).
std::optional<std::string> ReadFile(const std::string& path);
// Writes the file in one step: a reader, a crash or a power loss finds the old
// bytes or the new ones, never a part. Makes the folders it needs; writes
// through a symbolic link; an existing file keeps its mode. nullopt when
// written, otherwise "cannot write <path>: <why>".
std::optional<std::string> WriteFileAtomic(const std::string& path,
                                           const std::string& bytes);
// A name made safe for a file name: every character outside [A-Za-z0-9_.-]
// becomes '_'.
std::string SafeName(const std::string& name);
// The folder a path is in: "a/b.conf" -> "a", "b.conf" -> ".".
std::string FolderOf(const std::string& path);
// The path from the root, without ".", ".." and a slash at the end; nothing
// needs to be there. "" stays "".
std::string AbsolutePath(const std::string& path);
bool Exists(
    const std::string& path);  // anything at all, a broken symbolic link too
bool IsFolder(const std::string& path);
// The size of the file in bytes, or why it has none: "No such file or
// directory", "Is a directory".
std::variant<std::int64_t, std::string> SizeOf(const std::string& path);
// Why no file could be written there, found without touching anything: "there
// is no folder /x", "/x/y.mp4 cannot be written"; nullopt when one could. A
// path that ends in a slash is a folder the files would go to.
std::optional<std::string> WhyNotWritable(const std::string& path);
// Makes the folder and those it is in. nullopt when it is there, otherwise
// "cannot make <path>: <why>".
std::optional<std::string> MakeFolder(const std::string& path);
// The file's bytes and mode at another path, written as WriteFileAtomic writes:
// who has the old file open goes on reading it. nullopt when copied, otherwise
// "cannot copy <from>: <why>".
std::optional<std::string> CopyFile(const std::string& from,
                                    const std::string& to);
void Remove(const std::string& path);  // a file, or a folder with everything in
                                       // it; nothing when it is not there
// A file or a folder moved to a trash folder the freedesktop way (files/ and
// info/<name>.trashinfo), where a file manager can put it back; why not, or
// nullopt. Nothing is moved when the trash is on another disk.
std::optional<std::string> MoveToTrash(const std::string& path,
                                       const std::string& trash);
// When a file was last written, in whole seconds; 0 when there is none.
std::int64_t WrittenAt(const std::string& path);
void SetWrittenAt(const std::string& path, std::int64_t seconds);
// A search path "a:b::c" as its folders, empty parts left out
// (GPS_TEMPLATE_PATH, GPS_PIPELINE_PATH).
std::vector<std::string> PathList(const std::string& text);

// The files in folder whose names end with suffix and are longer than it, as
// full paths, sorted; none when the folder cannot be read.
std::vector<std::string> FilesIn(const std::string& folder,
                                 const std::string& suffix);
// The folders in folder, as full paths, sorted; hidden ones and symbolic links
// left out.
std::vector<std::string> FoldersIn(const std::string& folder);
// Everything in folder at any depth, as paths from it, sorted; hidden files and
// folders left out, links not followed. nullopt when some of it cannot be read.
struct Tree {
  std::vector<std::string> files, links;
};
std::optional<Tree> TreeOf(const std::string& folder);

// A new empty folder, in the system's temporary folder or in parent (made if it
// is not there); it goes, with everything in it, when this object goes.
class TempFolder {
 public:
  explicit TempFolder(const std::string& prefix,
                      const std::string& parent =
                          "");  // "gps-plugin" -> /tmp/gps-plugin-XXXXXX
  ~TempFolder();
  TempFolder(const TempFolder&) = delete;
  TempFolder& operator=(const TempFolder&) = delete;
  const std::string& path() const {
    return path_;
  }  // "" when it could not be made
  // Renames it to path, where nothing may be, and it stays. nullopt when it
  // did, otherwise why not.
  std::optional<std::string> KeepAs(const std::string& path);

 private:
  std::string path_;
};

}  // namespace gps::os

#endif  // GPS_OS_FILES_FILES_H_
