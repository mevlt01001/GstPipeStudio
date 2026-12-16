// files.cc – see files.h.
// SPDX-License-Identifier: MIT
#include "os/files/files.h"

#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>

namespace gps::os {
namespace {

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
  namespace fs = std::filesystem;
  std::error_code ec;
  std::string target = path;
  if (fs::exists(path, ec)) target = fs::canonical(path, ec).string();
  if (ec && ec != std::errc::no_such_file_or_directory) return ec.message();
  const std::string folder = FolderOf(target);
  ec.clear();
  fs::create_directories(folder, ec);
  if (ec) return ec.message();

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
  if (ok && std::rename(temporary.c_str(), target.c_str()) != 0)
    ok = false, reason = errno;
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
  while (file.read(part, sizeof part) || file.gcount() > 0)
    text.append(part, static_cast<size_t>(file.gcount()));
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
  std::error_code ec;
  std::string out =
      std::filesystem::absolute(path, ec).lexically_normal().string();
  while (out.size() > 1 && out.back() == '/') out.pop_back();
  return out;
}

bool exists(const std::string& path) {
  struct stat st{};
  return lstat(path.c_str(), &st) == 0;
}

bool IsFolder(const std::string& path) {
  struct stat st{};
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::optional<std::string> MakeFolder(const std::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  return ec ? std::optional<std::string>("cannot make " + path + ": " +
                                         ec.message())
            : std::nullopt;
}

std::optional<std::string> CopyFile(const std::string& from,
                                    const std::string& to) {
  struct stat st{};
  std::optional<std::string> why;
  if (::stat(from.c_str(), &st) != 0)
    why = std::strerror(errno);
  else if (const auto bytes = ReadFile(from))
    why = ReplaceFile(to, *bytes, st.st_mode & 07777);
  else
    why = "it cannot be read";
  return why ? std::optional<std::string>("cannot copy " + from + ": " + *why)
             : std::nullopt;
}

void remove(const std::string& path) {
  nftw(
      path.c_str(),
      [](const char* one, const struct stat*, int, FTW*) {
        return ::remove(one);
      },
      16, FTW_DEPTH | FTW_PHYS);
}

long WrittenAt(const std::string& path) {
  struct stat st{};
  return stat(path.c_str(), &st) == 0 ? static_cast<long>(st.st_mtim.tv_sec)
                                      : 0;
}

void SetWrittenAt(const std::string& path, long seconds) {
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
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
      continue;
    const std::string path = folder + "/" + name;
    struct stat st{};
    if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode))
      out.push_back(path);
  }
  closedir(dir);
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> FoldersIn(const std::string& folder) {
  std::vector<std::string> out;
  std::error_code ec;
  for (std::filesystem::directory_iterator entry(folder, ec), end;
       !ec && entry != end; entry.increment(ec)) {
    const std::string name = entry->path().filename().string();
    struct stat st{};
    if (name[0] != '.' && lstat(entry->path().c_str(), &st) == 0 &&
        S_ISDIR(st.st_mode))
      out.push_back(folder + "/" + name);
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::optional<Tree> TreeOf(const std::string& folder) {
  namespace fs = std::filesystem;
  Tree tree;
  std::error_code ec;
  for (fs::recursive_directory_iterator entry(folder, ec), end;
       !ec && entry != end; entry.increment(ec)) {
    if (entry->path().filename().string()[0] == '.') {
      entry.disable_recursion_pending();
      continue;
    }
    struct stat st{};
    if (lstat(entry->path().c_str(), &st) != 0) continue;
    const std::string path = entry->path().lexically_relative(folder).string();
    if (S_ISLNK(st.st_mode))
      tree.links.push_back(path);
    else if (S_ISREG(st.st_mode))
      tree.files.push_back(path);
  }
  if (ec) return std::nullopt;
  std::sort(tree.files.begin(), tree.files.end());
  std::sort(tree.links.begin(), tree.links.end());
  return tree;
}

TempFolder::TempFolder(const std::string& prefix, const std::string& parent) {
  const char* tmp = std::getenv("TMPDIR");
  std::error_code ec;
  if (!parent.empty()) std::filesystem::create_directories(parent, ec);
  std::string pattern =
      (!parent.empty() ? parent : std::string(tmp && *tmp ? tmp : "/tmp")) +
      "/" + prefix + "-XXXXXX";
  if (mkdtemp(pattern.data())) path_ = pattern;
}

std::optional<std::string> TempFolder::KeepAs(const std::string& path) {
  if (path_.empty()) return "cannot make " + path;
  const int why = exists(path)                                    ? EEXIST
                  : std::rename(path_.c_str(), path.c_str()) != 0 ? errno
                                                                  : 0;
  if (why != 0) return "cannot make " + path + ": " + std::strerror(why);
  path_.clear();
  return std::nullopt;
}

TempFolder::~TempFolder() {
  if (!path_.empty()) remove(path_);
}

}  // namespace gps::os
