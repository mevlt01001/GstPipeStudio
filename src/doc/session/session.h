// session.h – one document at work: opened, changed, undone, validated, saved.
// Secret: a document's life – the file it is in, whether it was changed since,
// whether what validation last said is still about it, and what the file says
// of it (complete; the number new names continue from).
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_SESSION_SESSION_H_
#define GPS_DOC_SESSION_SESSION_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "model/history/history.h"
#include "model/plan/plan.h"

namespace gps::doc {

struct Validation {
  engine::Report report;
  std::vector<std::string> left;  // the elements no source leads to; they were
                                  // not played, so report.complete is false
};

// The half of a validation that runs off the GUI thread takes this.
struct ValidationJob {
  std::int64_t at = 0;  // the document state it is of
  model::Plan played;   // what a source leads to, or all where none is
  std::vector<std::string> left;        // the elements no source leads to
  bool fresh = false;                   // played whatever is known of it
  std::optional<engine::Report> known;  // it was played before, and worked
};

// The engine's half: plays job.played (of an empty document it says so and does
// not ask the engine; nor for what is known). Uses only engine and job: any
// thread may call it.
engine::Report Play(engine::Engine& engine, const ValidationJob& job,
                    const engine::CancelToken& cancel);

// What another program did to the document's file since it was read or saved.
enum class OnDisk {
  kSame,     // nothing, or it holds what the document does
  kTaken,    // changed, and the document is as the file now: a step of its
             // own, which can be undone
  kChanged,  // changed, and the document has changes of its own: TakeFile or
             // KeepMine
  kBroken,   // changed, and cannot be read as it is now
  kGone,     // no longer there; said once, the document is not saved then
};

class Session {
 public:
  // The last library is the user's own: where a template is saved. projects:
  // the file that lists the user's projects; "": there is none.
  Session(engine::Engine& engine, std::vector<std::string> template_libraries,
          std::string projects = "")
      : engine_(engine),
        libraries_(std::move(template_libraries)),
        projects_(std::move(projects)),
        history_(model::Graph{}) {}

  const model::Graph& graph() const { return graph_; }
  const std::string& path() const {
    return path_;
  }  // "": never opened or saved
  bool modified() const {  // since it was opened or saved
    return history_.at() != file_at_;
  }
  // Which of its states is shown: another number after every change, the old
  // one after an undo.
  std::int64_t at() const { return history_.at(); }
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
  // The same as a document in no file, not changed: an example.
  std::optional<std::string> OpenCopy(const std::string& path);
  std::optional<std::string> Save(
      const std::string& path,
      bool overwrite);  // "": the file it is in; overwrite: another file that
                        // is there, or its own that another program changed.
                        // What it goes over is kept (doc.versions), and the
                        // file's project learns of it
  // The document as an earlier version was (doc::Version::path): a change like
  // any other, undone and saved as one.
  std::optional<std::string> BackTo(const std::string& version);
  // Looks at the file; takes what is there when no change of its own is lost.
  OnDisk CheckDisk();
  bool ChangedOnDisk() const;  // by another program: Save would go over it
  std::optional<std::string> TakeFile();  // as the file is now, a step
  void KeepMine();  // not saved then; Save goes over the file
  void New();       // an empty document in no file; what was there is gone
  // Work that was not saved, back from hot exit's backup: text, as a .conf, of
  // the file at path ("": in none). Modified until saved; not over changes.
  // file_text: what FileText() was then, so that a change since is seen;
  // none: not known, the file is taken as it is.
  std::optional<std::string> Restore(
      const std::string& path, std::string_view text,
      const std::optional<std::string>& file_text = std::nullopt);
  // The document's file, as last read or written; none: no file was there.
  const std::optional<std::string>& FileText() const { return file_text_; }

  // As another process has the document (the studio's window, for an AI
  // client's tools); what was here is gone. The validation stays when it is
  // still of the same.
  std::optional<std::string> Mirror(const std::string& path,
                                    std::string_view text, bool modified);

  // A step back or forth is a change too: it takes the validation away.
  bool CanUndo() const { return history_.CanUndo(); }
  bool CanRedo() const { return history_.CanRedo(); }
  void Undo();
  void Redo();

  std::variant<model::Plan, std::string> Plan()
      const;  // all of it, as it is run, saved and packaged; the string: why
              // there is none
  // The box each element of Plan() is drawn in: itself, or the template
  // reference it came from. Empty when there is no plan.
  std::map<std::string, std::string> Owners() const;
  // What validation and Run play: the part a source leads to, or all of it
  // where no element is one. The string: there is no plan.
  std::variant<model::Plan, std::string> PlayedPlan() const;
  // A validation in two halves, both on the GUI thread, Play() between them:
  // StartValidation, then FinishValidation with Play's report. Finish keeps it
  // when the document is still the one it was of, and returns what it kept.
  // A change that leaves what is played as it was, or an undo back to it, need
  // not play it again (a model takes seconds to load), unless fresh: the user
  // asked, or an element is another one now.
  std::variant<ValidationJob, std::string> StartValidation(
      bool fresh = false) const;
  std::optional<Validation> FinishValidation(const ValidationJob& job,
                                             engine::Report report);
  // All three, here and fresh (MCP). A cancelled one is not kept.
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
  std::string folder() const;      // "": it is in no file
  void Start(model::Graph graph);  // a new history: graph, as its file says
  void Holds(std::string text);    // the file: this, and it is the document
  void Show();  // graph_: history_.now() with what this keeps in its header

  engine::Engine& engine_;
  std::vector<std::string> libraries_;
  std::string projects_;
  model::History history_;
  model::Graph graph_;  // shown; what is saved
  std::string path_;
  std::int64_t file_at_ = 0;              // the state the file holds; -1: none
  std::optional<std::string> file_text_;  // as last read or written; none: no
                                          // file was there
  bool file_complete_ = false;            // what the file says of it
  int next_ = 0;  // the highest Header::next seen: an undone name never returns
  std::optional<Validation> validation_;
  // What was played last and worked, the newest at the end.
  std::vector<std::pair<model::Plan, engine::Report>> played_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_SESSION_SESSION_H_
