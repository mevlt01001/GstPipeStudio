// projectfile.cc – see projectfile.h.
// SPDX-License-Identifier: MIT
#include "doc/projectfile/projectfile.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/templates/templates.h"
#include "model/graph/graph.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

constexpr const char* kConfSection = "conf ";
constexpr const char* kSuffix = ".conf";

std::string NameOf(const std::string& path) {
  return path.substr(path.rfind('/') + 1);
}

// INI keys may not hold any character: a template's name is written in hex.
std::string Hex(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    char two[3];
    std::snprintf(two, sizeof two, "%02x", c);
    out += two;
  }
  return out;
}

std::string Unhex(const std::string& hex) {
  std::string out;
  for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
    out +=
        static_cast<char>(std::strtol(hex.substr(i, 2).c_str(), nullptr, 16));
  }
  return out;
}

}  // namespace

std::string ProjectFile::PathFor(const std::string& folder) {
  return folder + "/" + NameOf(folder) + ".gpsproj";
}

std::string ProjectFile::MainConf(const std::string& folder) {
  return folder + "/" + NameOf(folder) + ".conf";
}

std::optional<std::string> ProjectFile::Of(const std::string& conf) {
  const std::string path = PathFor(os::FolderOf(os::AbsolutePath(conf)));
  if (!os::Exists(path)) return std::nullopt;
  return path;
}

ProjectFile ProjectFile::Load(const std::string& path) {
  ProjectFile p;
  p.path_ = path;
  std::istringstream lines(os::ReadFile(path).value_or(""));
  TemplatesUsed* uses = nullptr;
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.starts_with("[") && line.ends_with("]")) {
      const std::string section = line.substr(1, line.size() - 2);
      uses = section.starts_with(kConfSection)
                 ? &p.confs_[section.substr(std::string(kConfSection).size())]
                 : nullptr;
      continue;
    }
    const std::size_t eq = line.find('=');
    if (!uses || eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    if (key != "file") (*uses)[Unhex(key)] = std::atoi(line.c_str() + eq + 1);
  }
  return p;
}

std::string ProjectFile::name() const {
  const std::string file = NameOf(path_);
  return file.substr(0, file.rfind('.'));
}

std::vector<std::string> ProjectFile::Confs() const {
  std::vector<std::string> out;
  for (const auto& [conf, uses] : confs_) out.push_back(conf);
  return out;
}

TemplatesUsed ProjectFile::Templates() const {
  TemplatesUsed all;
  for (const auto& [conf, uses] : confs_) {
    for (const auto& [name, revision] : uses) {
      const auto it = all.find(name);
      all[name] = it == all.end() ? revision : std::min(it->second, revision);
    }
  }
  return all;
}

TemplatesUsed ProjectFile::TemplatesOf(const std::string& conf) const {
  const auto it = confs_.find(NameOf(conf));
  return it == confs_.end() ? TemplatesUsed{} : it->second;
}

void ProjectFile::Record(const std::string& conf, const model::Graph& content,
                         const TemplateSource& source) {
  TemplatesUsed& uses = confs_[NameOf(conf)];
  uses.clear();
  for (const model::Graph::Template& t : content.templates()) {
    const std::string* name = t.Get("template");
    if (!content.IsReference(t) || !name) continue;
    const auto read = source(*name);
    const int revision = std::holds_alternative<model::Graph>(read)
                             ? std::get<model::Graph>(read).header().revision
                             : 0;
    const auto it = uses.find(*name);
    uses[*name] = it == uses.end() ? revision : std::min(it->second, revision);
  }
}

bool ProjectFile::Forget(const std::string& conf) {
  return confs_.erase(NameOf(conf)) > 0;
}

std::optional<std::string> ProjectFile::Save() const {
  std::string text = "[project]\nname=" + name() + "\nformat=1\n";
  for (const auto& [conf, uses] : confs_) {
    text += "\n[" + std::string(kConfSection) + conf + "]\nfile=" + conf + "\n";
    for (const auto& [t, revision] : uses) {
      text += Hex(t) + "=" + std::to_string(revision) + "\n";
    }
  }
  return os::WriteFileAtomic(path_, text);
}

ProjectContents ContentsOf(const std::string& folder) {
  return {os::FilesIn(folder, kSuffix),
          os::FilesIn(folder + "/templates", kSuffix)};
}

Made NewProject(const std::string& folder, const std::string& list_file) {
  if (os::Exists(ProjectFile::PathFor(folder)) ||
      os::Exists(ProjectFile::MainConf(folder))) {
    return {"", "there is a project at " + folder + " already"};
  }
  if (auto why = os::MakeFolder(folder)) return {"", *why};
  return AddPipeline(folder, NameOf(folder), list_file);
}

Made AddPipeline(const std::string& folder, const std::string& name,
                 const std::string& list_file) {
  const std::string file = name.ends_with(kSuffix) ? name : name + kSuffix;
  if (file[0] == '.' || file.find('/') != std::string::npos) {
    return {"", "\"" + name + "\" is no name for a file"};
  }
  const std::string conf = folder + "/" + file;
  if (os::Exists(conf)) return {"", "there is a file at " + conf + " already"};
  const model::Graph empty;
  if (auto why = os::WriteFileAtomic(conf, WriteConf(empty))) return {"", *why};
  ProjectFile p = ProjectFile::Load(ProjectFile::PathFor(folder));
  p.Record(conf, empty, FileSource(folder, {}));
  if (auto why = p.Save()) return {"", *why};
  if (auto why = RememberProject(list_file, p.path())) return {"", *why};
  return {conf, ""};
}

std::optional<std::string> RemovePipeline(const std::string& conf,
                                          const std::string& trash) {
  if (auto why = os::MoveToTrash(conf, trash)) return why;
  const std::optional<std::string> project = ProjectFile::Of(conf);
  if (!project) return std::nullopt;
  ProjectFile p = ProjectFile::Load(*project);
  return p.Forget(conf) ? p.Save() : std::nullopt;
}

std::optional<std::string> AfterSave(const std::string& conf,
                                     const model::Graph& content,
                                     const TemplateSource& source,
                                     const std::string& list_file) {
  const std::optional<std::string> project = ProjectFile::Of(conf);
  if (!project) return std::nullopt;
  ProjectFile p = ProjectFile::Load(*project);
  p.Record(conf, content, source);
  if (auto why = p.Save()) return why;
  return RememberProject(list_file, p.path());
}

std::optional<std::string> RememberProject(const std::string& list_file,
                                           const std::string& project) {
  if (list_file.empty()) return std::nullopt;
  std::vector<std::string> all = Projects(list_file);
  const std::string path = os::AbsolutePath(project);
  if (std::find(all.begin(), all.end(), path) != all.end()) return std::nullopt;
  all.push_back(path);
  std::string text;
  for (const std::string& p : all) text += p + "\n";
  return os::WriteFileAtomic(list_file, text);
}

std::vector<std::string> Projects(const std::string& list_file) {
  std::vector<std::string> out;
  std::istringstream lines(os::ReadFile(list_file).value_or(""));
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && os::Exists(line) &&
        std::find(out.begin(), out.end(), line) == out.end()) {
      out.push_back(line);
    }
  }
  return out;
}

std::vector<std::string> ProjectsUsing(const std::string& list_file,
                                       const std::string& template_name) {
  std::vector<std::string> out;
  for (const std::string& project : Projects(list_file)) {
    if (ProjectFile::Load(project).Templates().contains(template_name)) {
      out.push_back(project);
    }
  }
  return out;
}

}  // namespace gps::doc
