// projectfile.h – a project: a folder of pipelines and the one file that knows
// them and the templates each uses.
// Secret (C21): a project's layout (<folder>/<folder name>.gpsproj, its main
// <folder name>.conf, its templates/), the .gpsproj's format (v2's INI:
// [project] name and format, one [conf <file>] each, template names in hex
// with the revision used), and the per-user list of projects (one path a
// line; a project no longer on the disk drops out), which tells what a
// template's change reaches. A folder of pipelines without the file is shown as
// a project is; the file comes with its first pipeline made here.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_PROJECTFILE_PROJECTFILE_H_
#define GPS_V3_DOC_PROJECTFILE_PROJECTFILE_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "doc/templates/templates.h"
#include "model/graph/graph.h"

namespace gps::doc {

using TemplatesUsed = std::map<std::string, int>;  // name -> revision

class ProjectFile {
 public:
  static std::string PathFor(const std::string& folder);  // its .gpsproj
  static std::string MainConf(const std::string& folder);
  // The project a pipeline is part of: its folder's .gpsproj, when there is
  // one.
  static std::optional<std::string> Of(const std::string& conf);
  static ProjectFile Load(const std::string& path);  // empty: not there yet

  const std::string& path() const { return path_; }
  std::string name() const;
  std::vector<std::string> Confs() const;  // their file names
  TemplatesUsed Templates() const;         // each one's lowest revision
  TemplatesUsed TemplatesOf(const std::string& conf) const;
  // The pipeline was saved with this content: part of the project, using
  // the templates its references name, at the revision the source has.
  void Record(const std::string& conf, const model::Graph& content,
              const TemplateSource& source);
  bool Forget(const std::string& conf);  // false: not part of it
  std::optional<std::string> Save() const;

 private:
  std::string path_;
  std::map<std::string, TemplatesUsed> confs_;  // by file name
};

// Its pipelines as they are on the disk, whether the .gpsproj knows them or
// not, and the copies of templates they use: full paths, sorted.
struct ProjectContents {
  std::vector<std::string> pipelines, templates;
};
ProjectContents ContentsOf(const std::string& folder);

// A new project: the folder, its empty main pipeline and its file. Then an
// empty pipeline more, "yard" or "yard.conf". The answer: the pipeline's path,
// or why not. list_file: the user's list, which remembers the project.
struct Made {
  std::string conf, why;  // one of them is ""
};
Made NewProject(const std::string& folder, const std::string& list_file);
Made AddPipeline(const std::string& folder, const std::string& name,
                 const std::string& list_file);
// Out of its project, and its file to the trash. Its earlier versions stay.
std::optional<std::string> RemovePipeline(const std::string& conf,
                                          const std::string& trash);

// A pipeline was saved: its project, when it has one, records it, and the
// user's list ("": there is none) remembers the project. Why not, or nullopt.
std::optional<std::string> AfterSave(const std::string& conf,
                                     const model::Graph& content,
                                     const TemplateSource& source,
                                     const std::string& list_file);

// The user's list of projects, kept in list_file.
std::optional<std::string> RememberProject(const std::string& list_file,
                                           const std::string& project);
std::vector<std::string> Projects(const std::string& list_file);
std::vector<std::string> ProjectsUsing(const std::string& list_file,
                                       const std::string& template_name);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_PROJECTFILE_PROJECTFILE_H_
