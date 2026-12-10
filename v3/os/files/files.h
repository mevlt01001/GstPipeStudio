// files.h – reading and writing files whole, the names and paths files are found by, and temporary folders.
// Secret (C9): how files are read, written, named and held for a while.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace gps::os {

// The file's bytes; nullopt when it cannot be read (missing, a folder, no permission).
std::optional<std::string> readFile(const std::string& path);
// Writes the file in one step: a reader, a crash or a power loss finds the old bytes or the new ones, never a part.
// Makes the folders it needs; writes through a symbolic link; an existing file keeps its mode. nullopt when written,
// otherwise "cannot write <path>: <why>".
std::optional<std::string> writeFileAtomic(const std::string& path, const std::string& bytes);
// A name made safe for a file name: every character outside [A-Za-z0-9_.-] becomes '_'.
std::string safeName(const std::string& name);
// The folder a path is in: "a/b.conf" -> "a", "b.conf" -> ".".
std::string folderOf(const std::string& path);
// A search path "a:b::c" as its folders, empty parts left out (GPS_TEMPLATE_PATH, GPS_PIPELINE_PATH).
std::vector<std::string> pathList(const std::string& text);

// The files in folder whose names end with suffix and are longer than it, as full paths, sorted; none when the folder
// cannot be read.
std::vector<std::string> filesIn(const std::string& folder, const std::string& suffix);

// A new empty folder in the system's temporary folder; it goes, with everything in it, when this object goes.
class TempFolder {
public:
    explicit TempFolder(const std::string& prefix);  // "gps-plugin" -> /tmp/gps-plugin-XXXXXX
    ~TempFolder();
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    const std::string& path() const { return path_; }  // "" when it could not be made

private:
    std::string path_;
};

}  // namespace gps::os
