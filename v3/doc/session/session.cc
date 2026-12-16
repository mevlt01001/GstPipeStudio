// session.cc – see session.h.
// SPDX-License-Identifier: MIT
#include "doc/session/session.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/planning/planning.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

// The header's word that the document runs as it is.
void SetComplete(model::Graph& graph, bool complete) {
  model::Graph::Header header = graph.header();
  header.complete = complete;
  graph.SetHeader(header);
}

// A relative path would be from this process's folder, which whoever names the
// file does not know.
std::optional<std::string> PathProblem(const std::string& path) {
  if (path.empty()) return "name the file";
  if (path[0] != '/') return path + " is not a full path; it must start with /";
  return std::nullopt;
}

}  // namespace

std::optional<std::string> Session::Edit(
    const std::function<std::optional<std::string>(model::Graph&)>& change) {
  model::Graph changed = graph_;
  if (auto why = change(changed)) return why;
  if (WriteConf(changed) == WriteConf(graph_)) return std::nullopt;
  SetComplete(changed, false);
  graph_ = std::move(changed);
  modified_ = true;
  validation_.reset();
  return std::nullopt;
}

std::optional<std::string> Session::Open(const std::string& path) {
  if (auto why = PathProblem(path)) return why;
  const bool empty = graph_.elements().empty() && graph_.templates().empty();
  if (modified_ && !empty) return "the document has changes that are not saved";
  const std::string file = os::AbsolutePath(path);
  const auto text = os::ReadFile(file);
  if (!text) return "cannot read " + file;
  auto read = ReadConf(*text);
  if (auto* e = std::get_if<ConfError>(&read)) return file + ": " + e->text();
  graph_ = std::get<model::Graph>(std::move(read));
  path_ = file;
  modified_ = false;
  validation_.reset();
  return std::nullopt;
}

std::optional<std::string> Session::Save(const std::string& path,
                                         bool overwrite) {
  const std::string& asked = path.empty() ? path_ : path;
  if (auto why = PathProblem(asked)) return why;
  const std::string file = os::AbsolutePath(asked);
  if (file != path_ && !overwrite && os::Exists(file)) {
    return "there is a file at " + file + " already";
  }
  if (auto why = KeepTemplates(graph_, templates(), os::FolderOf(file))) {
    return why;  // so that it runs from there
  }
  if (auto why = os::WriteFileAtomic(file, WriteConf(graph_))) return why;
  path_ = file;
  modified_ = false;
  return std::nullopt;
}

std::variant<model::Plan, std::string> Session::Plan() const {
  return PlanOfDocument(graph_, folder(), libraries_);
}

std::string Session::folder() const {
  return path_.empty() ? "" : os::FolderOf(path_);
}

TemplateSource Session::templates() const {
  return FileSource(folder(), libraries_);
}

std::vector<TemplateFile> Session::TemplateFiles() const {
  return doc::TemplateFiles(folder(), libraries_);
}

std::optional<std::string> Session::SaveTemplate(const std::string& name,
                                                 bool overwrite) const {
  if (libraries_.empty()) return "there is no library to save it in";
  return doc::SaveTemplate(graph_, templates(), name, libraries_.back(),
                           overwrite);
}

std::variant<Validation, std::string> Session::Validate(
    const engine::CancelToken& cancel) {
  const auto planned = Plan();
  if (auto* why = std::get_if<std::string>(&planned)) return *why;
  const model::Plan& whole = std::get<model::Plan>(planned);

  const model::Plan played =
      Reached(whole, [&, known = std::map<std::string, bool>()](
                         const std::string& factory) mutable {
        const auto it = known.find(factory);
        if (it != known.end()) return it->second;
        const auto answer = engine_.Factory(factory);
        const auto* info = std::get_if<model::FactoryInfo>(&answer);
        return known[factory] =
                   !info || info->entry.is_source;  // one that is not installed
                                                    // is played, to hear it
      });
  Validation v;
  for (const auto& e : whole.elements) {
    if (!played.Find(e.name)) v.left.push_back(e.name);
  }
  if (played.elements.empty()) {
    v.report.message = "there is nothing to play: no element is a source";
  } else {
    v.report = engine_.Validate(played, {}, cancel);
  }
  if (!v.left.empty()) v.report.complete = false;
  if (cancel.cancelled()) return v;  // half a validation is not one to keep
  validation_ = v;
  SetComplete(graph_, v.report.complete);
  return v;
}

}  // namespace gps::doc
