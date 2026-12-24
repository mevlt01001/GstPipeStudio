// session.cc – see session.h.
// SPDX-License-Identifier: MIT
#include "doc/session/session.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/planning/planning.h"
#include "doc/projectfile/projectfile.h"
#include "doc/templates/templates.h"
#include "doc/versions/versions.h"
#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

// The part of whole a source leads to; an element that is not installed is
// played, to hear it. All of it when there is no source: that is a part, which
// the engine looks at as one.
model::Plan PlayedOf(const model::Plan& whole, engine::Engine& engine) {
  model::Plan reached =
      Reached(whole, [&, known = std::map<std::string, bool>()](
                         const std::string& factory) mutable {
        const auto it = known.find(factory);
        if (it != known.end()) return it->second;
        const auto answer = engine.Factory(factory);
        const auto* info = std::get_if<model::FactoryInfo>(&answer);
        return known[factory] = !info || info->entry.is_source;
      });
  return reached.elements.empty() ? whole : reached;
}

constexpr std::string_view kConf = ".conf";
constexpr size_t kKnownPlans = 8;  // undo goes back to a few of them

// A relative path would be from this process's folder, which whoever names the
// file does not know.
std::optional<std::string> PathProblem(const std::string& path) {
  if (path.empty()) return "name the file";
  if (path[0] != '/') return path + " is not a full path; it must start with /";
  return std::nullopt;
}

// But for what only a header says: the last check, the next name.
bool SameWork(model::Graph mine, const model::Graph& other) {
  model::Graph::Header header = mine.header();
  header.complete = other.header().complete;
  header.next = other.header().next;
  mine.SetHeader(header);
  return WriteConf(mine) == WriteConf(other);
}

}  // namespace

engine::Report Play(engine::Engine& engine, const ValidationJob& job,
                    const engine::CancelToken& cancel) {
  engine::Report report;
  if (job.played.elements.empty()) {
    report.message = engine::policy::kNothingYet;
  } else if (job.known) {
    report = *job.known;
  } else {
    report = engine.Validate(job.played, {}, cancel);
  }
  return report;
}

std::optional<std::string> Session::Edit(
    const std::function<std::optional<std::string>(model::Graph&)>& change) {
  model::Graph changed = graph_;
  if (auto why = change(changed)) return why;
  if (WriteConf(changed) == WriteConf(graph_)) return std::nullopt;
  next_ = std::max(next_, changed.header().next);
  history_.Add(std::move(changed));
  validation_.reset();
  Show();
  return std::nullopt;
}

void Session::Undo() {
  if (!history_.CanUndo()) return;
  history_.Undo();
  validation_.reset();
  Show();
}

void Session::Redo() {
  if (!history_.CanRedo()) return;
  history_.Redo();
  validation_.reset();
  Show();
}

void Session::New() {
  path_.clear();
  file_text_.reset();
  Start(model::Graph{});
}

void Session::Start(model::Graph graph) {
  next_ = graph.header().next;
  file_complete_ = graph.header().complete;
  history_.Reset(std::move(graph));
  file_at_ = history_.at();
  validation_.reset();
  Show();
}

void Session::Show() {
  graph_ = history_.now();
  model::Graph::Header header = graph_.header();
  header.next = std::max(header.next, next_);
  // Validation writes no step: an old step never says complete of itself.
  header.complete = validation_ ? validation_->report.complete
                                : history_.at() == file_at_ && file_complete_;
  graph_.SetHeader(header);
}

std::optional<std::string> Session::Open(const std::string& path) {
  if (auto why = PathProblem(path)) return why;
  const bool empty = graph_.elements().empty() && graph_.templates().empty();
  if (modified() && !empty) {
    return "the document has changes that are not saved";
  }
  const std::string file = os::AbsolutePath(path);
  const auto text = os::ReadFile(file);
  if (!text) return "cannot read " + file;
  auto read = ReadConf(*text);
  if (auto* e = std::get_if<ConfError>(&read)) return file + ": " + e->text();
  Start(std::get<model::Graph>(std::move(read)));
  path_ = file;
  file_text_ = text;
  return std::nullopt;
}

std::optional<std::string> Session::OpenCopy(const std::string& path) {
  if (auto why = Open(path)) return why;
  path_.clear();
  file_text_.reset();
  return std::nullopt;
}

std::optional<std::string> Session::Restore(
    const std::string& path, std::string_view text,
    const std::optional<std::string>& file_text) {
  const bool empty = graph_.elements().empty() && graph_.templates().empty();
  if (modified() && !empty) {
    return "the document has changes that are not saved";
  }
  auto read = ReadConf(text);
  if (auto* e = std::get_if<ConfError>(&read)) {
    return (path.empty() ? std::string("the backup") : path) + ": " + e->text();
  }
  Start(std::get<model::Graph>(std::move(read)));
  path_ = path.empty() ? path : os::AbsolutePath(path);
  file_at_ = -1;  // no state of its history is in the file
  file_text_ = path_.empty() ? std::nullopt
               : file_text   ? file_text
                             : os::ReadFile(path_);
  return std::nullopt;
}

std::optional<std::string> Session::Mirror(const std::string& path,
                                           std::string_view text,
                                           bool modified) {
  auto read = ReadConf(text);
  if (auto* e = std::get_if<ConfError>(&read)) return e->text();
  auto& there = std::get<model::Graph>(read);
  if (!SameWork(graph_, there)) Start(std::move(there));
  path_ = path;
  file_at_ = modified ? -1 : history_.at();
  file_text_ = path_.empty() ? std::nullopt : os::ReadFile(path_);
  return std::nullopt;
}

std::optional<std::string> Session::Save(const std::string& path,
                                         bool overwrite) {
  const std::string& asked = path.empty() ? path_ : path;
  if (auto why = PathProblem(asked)) return why;
  const std::string file = os::AbsolutePath(asked);
  if (file != path_ && !file.ends_with(kConf)) {  // ~/.bashrc is no pipeline
    return "a pipeline's file ends with " + std::string(kConf) + ": " + file +
           " does not";
  }
  if (file != path_ && !overwrite && os::Exists(file)) {
    return "there is a file at " + file + " already";
  }
  if (file == path_ && !overwrite && ChangedOnDisk()) {
    return "another program changed " + file +
           " since it was read: open it again, or overwrite it";
  }
  if (auto why = KeepTemplates(graph_, templates(), os::FolderOf(file))) {
    return why;  // so that it runs from there
  }
  const std::string text = WriteConf(graph_);
  if (auto why = KeepVersion(file, text)) return why;
  if (auto why = os::WriteFileAtomic(file, text)) return why;
  path_ = file;
  Holds(text);
  if (auto why = AfterSave(file, graph_, templates(), projects_)) {
    return "it is saved, but its project does not know it: " + *why;
  }
  return std::nullopt;
}

void Session::Holds(std::string text) {
  file_text_ = std::move(text);
  file_at_ = history_.at();
  file_complete_ = graph_.header().complete;
}

bool Session::ChangedOnDisk() const {
  if (path_.empty()) return false;
  const auto text = os::ReadFile(path_);
  return text && text != file_text_;
}

OnDisk Session::CheckDisk() {
  if (path_.empty()) return OnDisk::kSame;
  const auto text = os::ReadFile(path_);
  if (text == file_text_) return OnDisk::kSame;
  if (!text) {
    file_text_.reset();
    file_at_ = -1;
    return OnDisk::kGone;
  }
  auto read = ReadConf(*text);
  auto* there = std::get_if<model::Graph>(&read);
  if (there == nullptr) return OnDisk::kBroken;
  if (SameWork(graph_, *there)) {
    Holds(*text);
    return OnDisk::kSame;
  }
  if (modified()) return OnDisk::kChanged;
  TakeFile();
  return OnDisk::kTaken;
}

std::optional<std::string> Session::TakeFile() {
  const auto text = os::ReadFile(path_);
  if (!text) return "cannot read " + path_;
  auto read = ReadConf(*text);
  if (auto* e = std::get_if<ConfError>(&read)) return path_ + ": " + e->text();
  const bool complete = std::get<model::Graph>(read).header().complete;
  Edit([&](model::Graph& g) -> std::optional<std::string> {
    g = std::get<model::Graph>(std::move(read));
    return std::nullopt;
  });
  Holds(*text);
  file_complete_ = complete;
  Show();
  return std::nullopt;
}

void Session::KeepMine() {
  file_text_ = os::ReadFile(path_);
  file_at_ = -1;
}

std::optional<std::string> Session::BackTo(const std::string& version) {
  const auto text = os::ReadFile(version);
  if (!text) return "cannot read " + version;
  auto read = ReadConf(*text);
  if (auto* e = std::get_if<ConfError>(&read)) {
    return "that version cannot be read: " + e->text();
  }
  return Edit([&](model::Graph& g) -> std::optional<std::string> {
    g = std::get<model::Graph>(std::move(read));
    return std::nullopt;
  });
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

std::map<std::string, std::string> Session::Owners() const {
  std::map<std::string, std::string> owners;
  if (!std::holds_alternative<model::Graph>(
          Expand(graph_, templates(), &owners))) {
    return {};
  }
  for (const auto& e : graph_.elements()) owners[e.name] = e.name;
  return owners;
}

std::variant<model::Plan, std::string> Session::PlayedPlan() const {
  const auto planned = Plan();
  if (const auto* why = std::get_if<std::string>(&planned)) return *why;
  return PlayedOf(std::get<model::Plan>(planned), engine_);
}

std::variant<ValidationJob, std::string> Session::StartValidation(
    bool fresh) const {
  const auto planned = Plan();
  if (const auto* why = std::get_if<std::string>(&planned)) return *why;
  const model::Plan& whole = std::get<model::Plan>(planned);
  ValidationJob job{history_.at(), PlayedOf(whole, engine_), {}, fresh, {}};
  const auto it = std::ranges::find(
      played_, job.played, &std::pair<model::Plan, engine::Report>::first);
  if (!fresh && it != played_.end()) job.known = it->second;
  for (const auto& e : whole.elements) {
    if (!job.played.Find(e.name)) job.left.push_back(e.name);
  }
  return job;
}

std::optional<Validation> Session::FinishValidation(const ValidationJob& job,
                                                    engine::Report report) {
  if (job.fresh) played_.clear();  // the world may be another one now
  if (!job.known && report.status == engine::Report::Status::kOk &&
      !job.played.elements.empty()) {
    if (played_.size() == kKnownPlans) played_.erase(played_.begin());
    played_.emplace_back(job.played, report);
  }
  if (job.at != history_.at()) return std::nullopt;  // of another document
  if (!job.left.empty()) report.complete = false;    // they were not played
  validation_ = Validation{std::move(report), job.left};
  Show();
  return validation_;
}

std::variant<Validation, std::string> Session::Validate(
    const engine::CancelToken& cancel) {
  auto started = StartValidation(/*fresh=*/true);
  if (auto* why = std::get_if<std::string>(&started)) return *why;
  const ValidationJob& job = std::get<ValidationJob>(started);
  engine::Report report = Play(engine_, job, cancel);
  if (cancel.cancelled()) {  // half a validation is not one to keep
    return Validation{std::move(report), job.left};
  }
  return *FinishValidation(job, std::move(report));
}

}  // namespace gps::doc
