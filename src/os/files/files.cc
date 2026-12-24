// files.cc – see files.h.
// SPDX-License-Identifier: MIT
#include "os/files/files.h"

#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <ios>
#include <optional>
#include <random>
#include <string>
#include <variant>
#include <vector>

namespace gps::os {
namespace {

// The names in folder but "." and ".."; nullopt when it cannot be read.
std::optional<std::vector<std::string>> NamesIn(const std::string& folder) {
  DIR* dir = opendir(folder.c_str());
  if (!dir) return std::nullopt;
  std::vector<std::string> names;
  while (const dirent* entry = readdir(dir)) {
    const std::string name = entry->d_name;
    if (name != "." && name != "..") names.push_back(name);
  }
  closedir(dir);
  return names;
}

// Makes the folder and those it is in; 0 when it is there, otherwise the errno.
int MakeFolders(const std::string& path) {
  for (size_t end = path.find('/', 1);; end = path.find('/', end + 1)) {
    const std::string part = path.substr(0, end);
    if (!part.empty() && ::mkdir(part.c_str(), 0777) != 0 && errno != EEXIST) {
      return errno;
    }
    if (end == std::string::npos) break;
  }
  return IsFolder(path) ? 0 : path.empty() ? ENOENT : ENOTDIR;
}

// Adds what is in folder/inner (inner "" = folder itself) to tree, as paths
// from folder; false when some of it cannot be read.
bool AddTree(const std::string& folder, const std::string& inner, Tree& tree) {
  const auto names = NamesIn(inner.empty() ? folder : folder + "/" + inner);
  if (!names) return false;
  for (const std::string& name : *names) {
    if (name[0] == '.') continue;
    const std::string path = inner.empty() ? name : inner + "/" + name;
    struct stat st{};
    if (lstat((folder + "/" + path).c_str(), &st) != 0) continue;
    if (S_ISLNK(st.st_mode)) {
      tree.links.push_back(path);
    } else if (S_ISREG(st.st_mode)) {
      tree.files.push_back(path);
    } else if (S_ISDIR(st.st_mode) && !AddTree(folder, path, tree)) {
      return false;
    }
  }
  return true;
}

// Every byte, and on the disk: a power loss after the rename finds the whole
// file.
bool WriteAll(int fd, const std::string& bytes) {
  for (size_t done = 0; done < bytes.size();) {
    const ssize_t n = ::write(fd, bytes.data() + done, bytes.size() - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return ::fsync(fd) == 0;
}

void SyncFolder(const std::string& folder) {
  const int fd = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (fd < 0) return;
  ::fsync(fd);
  ::close(fd);
}

// The file, replaced in one step; mode: nullopt = the old file's, a new one's
// from the umask. Why not.
std::optional<std::string> ReplaceFile(const std::string& path,
                                       const std::string& bytes,
                                       std::optional<mode_t> mode) {
  std::string target = path;
  if (char* real = ::realpath(path.c_str(), nullptr)) {
    target = real;
    std::free(real);
  } else if (errno != ENOENT && errno != ENOTDIR) {
    return std::strerror(errno);
  }
  const std::string folder = FolderOf(target);
  if (const int why = MakeFolders(folder)) return std::strerror(why);

  // Beside the target: a rename replaces it in one step only within one file
  // system.
  const std::string temporary =
      target + ".tmp" + std::to_string(std::random_device{}());
  struct stat old{};
  if (!mode && ::stat(target.c_str(), &old) == 0) mode = old.st_mode & 07777;
  const int fd =
      ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
  if (fd < 0) return std::strerror(errno);
  bool ok = (!mode || ::fchmod(fd, *mode) == 0) && WriteAll(fd, bytes);
  int reason = ok ? 0 : errno;
  if (::close(fd) != 0 && ok) ok = false, reason = errno;
  if (ok && std::rename(temporary.c_str(), target.c_str()) != 0) {
    ok = false, reason = errno;
  }
  if (!ok) {
    std::remove(temporary.c_str());
    return std::strerror(reason);
  }
  SyncFolder(folder);
  return std::nullopt;
}

}  // namespace

std::optional<std::string> ReadFile(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  std::string text;
  char part[65536];
  while (file.read(part, sizeof part) || file.gcount() > 0) {
    text.append(part, static_cast<size_t>(file.gcount()));
  }
  if (file.bad()) return std::nullopt;  // a folder too
  return text;
}

std::optional<std::string> WriteFileAtomic(const std::string& path,
                                           const std::string& bytes) {
  const auto why = ReplaceFile(path, bytes, std::nullopt);
  return why ? std::optional<std::string>("cannot write " + path + ": " + *why)
             : std::nullopt;
}

std::string SafeName(const std::string& name) {
  std::string out = name;
  for (char& c : out) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
    if (!ok) c = '_';
  }
  return out;
}

std::string FolderOf(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? "."
         : slash == 0               ? "/"
                                    : path.substr(0, slash);
}

std::string AbsolutePath(const std::string& path) {
  if (path.empty()) return "";
  std::string full = path;
  if (path[0] != '/') {
    if (char* here = ::getcwd(nullptr, 0)) {
      full = std::string(here) + "/" + path;
      std::free(here);
    }
  }
  std::vector<std::string> parts;
  for (size_t start = 0; start <= full.size();) {
    size_t slash = full.find('/', start);
    if (slash == std::string::npos) slash = full.size();
    const std::string part = full.substr(start, slash - start);
    if (part == "..") {
      if (!parts.empty()) parts.pop_back();
    } else if (!part.empty() && part != ".") {
      parts.push_back(part);
    }
    start = slash + 1;
  }
  std::string out;
  for (const std::string& part : parts) out += "/" + part;
  return out.empty() ? "/" : out;
}

bool Exists(const std::string& path) {
  struct stat st{};
  return lstat(path.c_str(), &st) == 0;
}

bool IsFolder(const std::string& path) {
  struct stat st{};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::variant<std::int64_t, std::string> SizeOf(const std::string& path) {
  struct stat st{};
  if (stat(path.c_str(), &st) != 0) return std::string(std::strerror(errno));
  if (S_ISDIR(st.st_mode)) return std::string(std::strerror(EISDIR));
  if (!S_ISREG(st.st_mode)) return std::string(std::strerror(EOPNOTSUPP));
  return static_cast<std::int64_t>(st.st_size);
}

std::optional<std::string> WhyNotWritable(const std::string& path) {
  const std::string file = AbsolutePath(path);
  const std::string folder = AbsolutePath(FolderOf(path));
  if (!IsFolder(folder)) return "there is no folder " + folder;
  if (file != folder && IsFolder(file)) {
    return file + " is a folder: name a file in it";
  }
  const std::string& there = Exists(file) ? file : folder;
  if (::access(there.c_str(), W_OK) != 0) return file + " cannot be written";
  return std::nullopt;
}

std::optional<std::string> MakeFolder(const std::string& path) {
  if (const int why = MakeFolders(path)) {
    return "cannot make " + path + ": " + std::strerror(why);
  }
  return std::nullopt;
}

std::optional<std::string> CopyFile(const std::string& from,
                                    const std::string& to) {
  struct stat st{};
  std::optional<std::string> why;
  if (::stat(from.c_str(), &st) != 0) {
    why = std::strerror(errno);
  } else if (const auto bytes = ReadFile(from)) {
    why = ReplaceFile(to, *bytes, st.st_mode & 07777);
  } else {
    why = "it cannot be read";
  }
  return why ? std::optional<std::string>("cannot copy " + from + ": " + *why)
             : std::nullopt;
}

void Remove(const std::string& path) {
  nftw(
      path.c_str(),
      [](const char* one, const struct stat*, int, FTW*) {
        return ::remove(one);
      },
      16, FTW_DEPTH | FTW_PHYS);
}

std::optional<std::string> MoveToTrash(const std::string& path,
                                       const std::string& trash) {
  const std::string full = AbsolutePath(path);
  if (!Exists(full)) return "there is nothing at " + full;
  for (const char* part : {"/files", "/info"}) {
    if (auto why = MakeFolder(trash + part)) return why;
  }
  const std::string base = full.substr(full.rfind('/') + 1);
  std::string name = base;
  for (int n = 2; Exists(trash + "/files/" + name) ||
                  Exists(trash + "/info/" + name + ".trashinfo");
       ++n) {
    name = base + "." + std::to_string(n);
  }
  std::string url;  // the path, percent-encoded but for its safe characters
  for (const unsigned char c : full) {
    if (std::isalnum(c) || std::strchr("/-_.~", c)) {
      url += static_cast<char>(c);
    } else {
      char hex[4];
      std::snprintf(hex, sizeof hex, "%%%02X", c);
      url += hex;
    }
  }
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  char date[32];
  std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", &local);
  const std::string info = trash + "/info/" + name + ".trashinfo";
  if (auto why = WriteFileAtomic(info, "[Trash Info]\nPath=" + url +
                                           "\nDeletionDate=" + date + "\n")) {
    return why;
  }
  if (::rename(full.c_str(), (trash + "/files/" + name).c_str()) != 0) {
    const std::string why = std::strerror(errno);
    ::remove(info.c_str());
    return "cannot move " + full + " to the trash: " + why;
  }
  return std::nullopt;
}

std::int64_t WrittenAt(const std::string& path) {
  struct stat st{};
  return stat(path.c_str(), &st) == 0
             ? static_cast<std::int64_t>(st.st_mtim.tv_sec)
             : 0;
}

void SetWrittenAt(const std::string& path, std::int64_t seconds) {
  const timespec times[2] = {{0, UTIME_OMIT}, {seconds, 0}};
  utimensat(AT_FDCWD, path.c_str(), times, 0);
}

std::vector<std::string> PathList(const std::string& text) {
  std::vector<std::string> out;
  for (size_t start = 0;;) {
    const size_t colon = text.find(':', start);
    const std::string part = text.substr(start, colon - start);
    if (!part.empty()) out.push_back(part);
    if (colon == std::string::npos) return out;
    start = colon + 1;
  }
}

std::vector<std::string> FilesIn(const std::string& folder,
                                 const std::string& suffix) {
  std::vector<std::string> out;
  DIR* dir = opendir(folder.c_str());
  if (!dir) return out;
  while (const dirent* entry = readdir(dir)) {
    const std::string name = entry->d_name;
    if (name.size() <= suffix.size() ||
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
      continue;
    }
    const std::string path = folder + "/" + name;
    struct stat st{};
    if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
      out.push_back(path);
    }
  }
  closedir(dir);
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> FoldersIn(const std::string& folder) {
  std::vector<std::string> out;
  for (const std::string& name :
       NamesIn(folder).value_or(std::vector<std::string>{})) {
    const std::string path = folder + "/" + name;
    struct stat st{};
    if (name[0] != '.' && lstat(path.c_str(), &st) == 0 &&
        S_ISDIR(st.st_mode)) {
      out.push_back(path);
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::optional<Tree> TreeOf(const std::string& folder) {
  Tree tree;
  if (!AddTree(folder, "", tree)) return std::nullopt;
  std::sort(tree.files.begin(), tree.files.end());
  std::sort(tree.links.begin(), tree.links.end());
  return tree;
}

TempFolder::TempFolder(const std::string& prefix, const std::string& parent) {
  const char* tmp = std::getenv("TMPDIR");
  if (!parent.empty()) MakeFolders(parent);
  std::string pattern =
      (!parent.empty() ? parent : std::string(tmp && *tmp ? tmp : "/tmp")) +
      "/" + prefix + "-XXXXXX";
  if (mkdtemp(pattern.data())) path_ = pattern;
}

std::optional<std::string> TempFolder::KeepAs(const std::string& path) {
  if (path_.empty()) return "cannot make " + path;
  const int why = Exists(path)                                    ? EEXIST
                  : std::rename(path_.c_str(), path.c_str()) != 0 ? errno
                                                                  : 0;
  if (why != 0) return "cannot make " + path + ": " + std::strerror(why);
  path_.clear();
  return std::nullopt;
}

TempFolder::~TempFolder() {
  if (!path_.empty()) Remove(path_);
}

}  // namespace gps::os
