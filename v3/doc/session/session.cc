// session.cc – see session.h.
// SPDX-License-Identifier: MIT
#include "doc/session/session.h"

#include <map>

#include "doc/conffile/conffile.h"
#include "doc/planning/planning.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

// The header's word that the document runs as it is.
void setComplete(model::Graph& graph, bool complete) {
  model::Graph::Header header = graph.header();
  header.complete = complete;
  graph.setHeader(header);
}

// A relative path would be from this process's folder, which whoever names the
// file does not know.
std::optional<std::string> pathProblem(const std::string& path) {
  if (path.empty()) return "name the file";
  if (path[0] != '/') return path + " is not a full path; it must start with /";
  return std::nullopt;
}

}  // namespace

std::optional<std::string> Session::edit(
    const std::function<std::optional<std::string>(model::Graph&)>& change) {
  model::Graph changed = graph_;
  if (auto why = change(changed)) return why;
  if (writeConf(changed) == writeConf(graph_)) return std::nullopt;
  setComplete(changed, false);
  graph_ = std::move(changed);
  modified_ = true;
  validation_.reset();
  return std::nullopt;
}

std::optional<std::string> Session::open(const std::string& path) {
  if (auto why = pathProblem(path)) return why;
  const bool empty = graph_.elements().empty() && graph_.templates().empty();
  if (modified_ && !empty) return "the document has changes that are not saved";
  const std::string file = os::absolutePath(path);
  const auto text = os::readFile(file);
  if (!text) return "cannot read " + file;
  auto read = readConf(*text);
  if (auto* e = std::get_if<ConfError>(&read)) return file + ": " + e->text();
  graph_ = std::get<model::Graph>(std::move(read));
  path_ = file;
  modified_ = false;
  validation_.reset();
  return std::nullopt;
}

std::optional<std::string> Session::save(const std::string& path,
                                         bool overwrite) {
  const std::string& asked = path.empty() ? path_ : path;
  if (auto why = pathProblem(asked)) return why;
  const std::string file = os::absolutePath(asked);
  if (file != path_ && !overwrite && os::exists(file))
    return "there is a file at " + file + " already";
  if (auto why = keepTemplates(graph_, templates(), os::folderOf(file)))
    return why;  // so that it runs from there
  if (auto why = os::writeFileAtomic(file, writeConf(graph_))) return why;
  path_ = file;
  modified_ = false;
  return std::nullopt;
}

std::variant<model::Plan, std::string> Session::plan() const {
  return planOfDocument(graph_, folder(), libraries_);
}

std::string Session::folder() const {
  return path_.empty() ? "" : os::folderOf(path_);
}

TemplateSource Session::templates() const {
  return fileSource(folder(), libraries_);
}

std::vector<TemplateFile> Session::templateFiles() const {
  return doc::templateFiles(folder(), libraries_);
}

std::optional<std::string> Session::saveTemplate(const std::string& name,
                                                 bool overwrite) const {
  if (libraries_.empty()) return "there is no library to save it in";
  return doc::saveTemplate(graph_, templates(), name, libraries_.back(),
                           overwrite);
}

std::variant<Validation, std::string> Session::validate(
    const engine::CancelToken& cancel) {
  const auto planned = plan();
  if (auto* why = std::get_if<std::string>(&planned)) return *why;
  const model::Plan& whole = std::get<model::Plan>(planned);

  const model::Plan played =
      reached(whole, [&, known = std::map<std::string, bool>()](
                         const std::string& factory) mutable {
        const auto it = known.find(factory);
        if (it != known.end()) return it->second;
        const auto answer = engine_.factory(factory);
        const auto* info = std::get_if<model::FactoryInfo>(&answer);
        return known[factory] =
                   !info || info->entry.isSource;  // one that is not installed
                                                   // is played, to hear it
      });
  Validation v;
  for (const auto& e : whole.elements) {
    if (!played.find(e.name)) v.left.push_back(e.name);
  }
  if (played.elements.empty())
    v.report.message = "there is nothing to play: no element is a source";
  else
    v.report = engine_.validate(played, {}, cancel);
  if (!v.left.empty()) v.report.complete = false;
  if (cancel.cancelled()) return v;  // half a validation is not one to keep
  validation_ = v;
  setComplete(graph_, v.report.complete);
  return v;
}

}  // namespace gps::doc
