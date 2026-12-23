// commands.h – the studio's commands: names, keys, and why one is off.
// Secret (C34): the set of commands and the rules that turn them off (v2's
// texts: gui/mainwindow.cpp, studio/documents/document/controller.cpp). The
// window runs a command; this knows nothing of Qt or of the document.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_COMMANDS_COMMANDS_H_
#define GPS_V3_COMMANDS_COMMANDS_H_

#include <span>
#include <string>
#include <string_view>

namespace gps::commands {

enum class Command {
  kNew,
  kOpen,
  kSave,
  kSaveAs,
  kSaveTemplate,
  kNewProject,   // a folder of pipelines (doc.projectfile)
  kOpenProject,  // one of them, or any folder
  kHistory,      // the document's earlier versions, listed
  kImport,
  kExport,  // the document as a shared library (ship.package)
  kCloseTab,
  kNewElement,    // a custom element (forge.workshop), opened in its studio
  kOpenElement,   // one of them, in its studio
  kBuildElement,  // one of them, built and installed
  kQuit,
  kUndo,
  kRedo,
  kCut,  // the selected boxes and the links between them: kCopy and kDelete
  kCopy,
  kPaste,
  kDuplicate,
  kDelete,
  kSelectAll,
  kSettings,  // the choices the studio keeps
  kArrange,   // the layout places every box again
  kValidate,
  kRun,
  kStop,
};
std::span<const Command> All();

// What the last validation said; Run needs kReady.
enum class Verdict { kNone, kProblem, kIncomplete, kReady };

struct State {
  bool engine_ready = false;
  bool empty = true;
  bool can_undo = false;
  bool can_redo = false;
  bool has_selection = false;
  bool has_box = false;  // it is elements or templates, not a link
  bool by_hand = false;  // a box was moved: the layout is not the studio's
  bool validating = false;
  bool running = false;
  bool busy = false;      // open, import or a catalog question runs off the GUI
  bool building = false;  // a custom element is built and installed
  bool in_studio = false;  // the tab is a custom element's: undo and redo are
                           // its own, and no pipeline is in front
  Verdict verdict = Verdict::kNone;
};

struct CommandText {
  std::string_view text;      // "&Save"
  std::string_view keys;      // "Ctrl+S"; "": none; "; " between two
  std::string_view tip = "";  // what it does; "": its text says it
};
CommandText TextOf(Command command);

// "": on; otherwise why not, which the tooltip says. The canvas, the element
// list and the property form follow WhyOff(kDelete, ...).
std::string WhyOff(Command command, const State& state);

}  // namespace gps::commands

#endif  // GPS_V3_COMMANDS_COMMANDS_H_
