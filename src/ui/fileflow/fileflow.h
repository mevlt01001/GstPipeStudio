// fileflow.h – the file commands, and the question before a document is left.
// Secret: which question comes before New, Open, Import and closing (Save /
// Don't Save / Cancel); that Save goes to Save As when the document is in no
// file; what Import asks, how long it plays to find late pads, and that it
// opens a new document; the words of a failure. The window shows what is opened
// or saved; this asks and writes.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_FILEFLOW_FILEFLOW_H_
#define GPS_UI_FILEFLOW_FILEFLOW_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "qtui/background.h"
#include "qtui/prompt.h"

namespace gps::ui {

class FileFlow {
 public:
  // Where a document came from.
  enum class From {
    kFile,
    kCopy,     // of a file, which the document is not in
    kCommand,  // a gst-launch line, which was played to read it
    kLink,     // someone gave it
  };
  struct Hooks {
    std::function<void(From)> opened;  // another document is here
    std::function<void()> refused;     // an import came to nothing
    std::function<void()> saved;       // a file or a template was written
    std::function<void(int)> busy;     // +1, then -1: work off the GUI thread
    std::function<void(const std::string&)> say;  // a short word of success
    std::function<void()> changed_on_disk;  // not saved: that is asked first
  };
  // engine: the one Import plays with. background: the window's, which
  // outlives this.
  FileFlow(doc::Session& session, engine::Engine& engine, qtui::Prompt& prompt,
           qtui::Background& background, Hooks hooks);

  bool AskDiscard();  // the changes asked about; true: go on
  bool Reading() const { return reading_ != nullptr; }  // a command
  void Cancel();  // the command that is read: nothing comes of it
  void Open(const std::string& path);
  void OpenCopy(const std::string& path);  // as one that is in no file
  bool Import();  // false: nothing was asked for (cancelled)
  // What Import takes, without the question: a gst-launch command or a link.
  static bool Takes(const std::string& text);
  // Text it cannot take is shown again with the reason, to be mended.
  bool ImportText(const std::string& text);
  // A gst-launch line into the document, which is empty; it is not played.
  void Begin(const std::string& launch);
  bool Save();  // true: written
  // Where it is told to, without a question; the string says why not.
  std::optional<std::string> SaveTo(const std::string& path, bool overwrite);
  bool SaveAs();
  void SaveTemplate();

 private:
  using Opening =
      std::optional<std::string> (doc::Session::*)(const std::string&);
  void Replace(const std::string& path, Opening open, From from);
  bool Ask(const std::string& suggested, const std::string& why);
  // What a line describes, off the GUI thread, into the document; or why not.
  void Read(const std::string& launch, std::int64_t probe_ms,
            const std::function<void()>& before,
            const std::function<void(const std::string&)>& refused);
  bool OpenLink(const std::string& link);           // as Import
  void Take(const model::Graph& graph, From from);  // it is the document now

  doc::Session& session_;
  engine::Engine& engine_;
  qtui::Prompt& prompt_;
  qtui::Background& background_;
  Hooks hooks_;
  std::shared_ptr<engine::CancelToken> reading_;  // while one is read
};

}  // namespace gps::ui

#endif  // GPS_UI_FILEFLOW_FILEFLOW_H_
