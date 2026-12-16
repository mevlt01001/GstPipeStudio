// session.h – one document at work: opened, changed, validated, saved.
// Secret: a document's life – the file it is in, whether it was changed since,
// and whether what validation last said is still about it.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_SESSION_SESSION_H_
#define GPS_V3_DOC_SESSION_SESSION_H_

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

struct Validation {
  engine::Report report;
  std::vector<std::string> left;  // the elements no source leads to; they were
                                  // not played, so report.complete is false
};

class Session {
 public:
  // The last library is the user's own: where a template is saved.
  Session(engine::Engine& engine, std::vector<std::string> template_libraries)
      : engine_(engine), libraries_(std::move(template_libraries)) {}

  const model::Graph& graph() const { return graph_; }
  const std::string& path() const {
    return path_;
  }  // "": never opened or saved
  bool modified() const { return modified_; }  // since it was opened or saved
  const std::optional<Validation>& validation() const {
    return validation_;
  }  // the last one; none after a change

  // These say why not; nullopt: done. A refused one leaves everything as it
  // was.
  std::optional<std::string> Edit(
      const std::function<std::optional<std::string>(model::Graph&)>&
          change);  // all of it or nothing
  std::optional<std::string> Open(
      const std::string& path);  // not over changes that are not saved
  std::optional<std::string> Save(
      const std::string& path,
      bool overwrite);  // "": the file it is in; overwrite: another file that
                        // is there

  std::variant<model::Plan, std::string> Plan()
      const;  // all of it, as it is run, saved and packaged; the string: why
              // there is none
  // Plays the part a source leads to. The string: there is no plan.
  std::variant<Validation, std::string> Validate(
      const engine::CancelToken& cancel);

  // The templates the document may refer to: those beside its file, then the
  // libraries'.
  TemplateSource templates() const;
  std::vector<TemplateFile> TemplateFiles() const;
  std::optional<std::string> SaveTemplate(
      const std::string& name,
      bool overwrite) const;  // the document as one; the string: why not

 private:
  std::string folder() const;  // "": it is in no file

  engine::Engine& engine_;
  std::vector<std::string> libraries_;
  model::Graph graph_;
  std::string path_;
  bool modified_ = false;
  std::optional<Validation> validation_;
};

}  // namespace gps::doc

#endif  // GPS_V3_DOC_SESSION_SESSION_H_
