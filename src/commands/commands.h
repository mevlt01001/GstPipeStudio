// commands.h – the studio's commands: names, keys, and why one is off.
// Secret: the set of commands and the rules that turn them off. The window runs
// a command; this knows nothing of Qt or of the document.
// SPDX-License-Identifier: MIT
#ifndef GPS_COMMANDS_COMMANDS_H_
#define GPS_COMMANDS_COMMANDS_H_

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
  kActivity,     // what AI clients did, listed
  kImport,
  kExport,       // the document as a shared library (ship.package)
  kSavePicture,  // the document drawn (doc.picture)
  kCopyLaunch,   // as a gst-launch-1.0 command (doc.launchsyntax)
  kCopyLink,     // as a web address (doc.sharelink)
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
  kFind,        // boxes of the pipeline, by what is typed
  kSettings,    // the choices the studio keeps
  kArrange,     // the layout places every box again
  kSetOutside,  // what whoever runs the pipeline can set, listed
  kAskAi,       // about this pipeline, in an AI app
  kValidate,    // "Check": it is played for a moment, unseen
  kRun,
  kStop,
  kPalette,     // commands and elements, found by typing
  kTogglePane,  // Problems, Live or Log, below the canvas
  kZoomIn,
  kZoomOut,
  kActualSize,
  kFit,
  kNextTab,
  kPreviousTab,
  kGuide,  // the Help menu's, all of ui.help
  kExample,
  kShortcuts,
  kMissing,  // what gps-doctor says
  kReport,
  kLicenses,
  kAbout,
};
std::span<const Command> All();

// What the last check said; Run needs kReady. kPart: nothing in it is a source.
enum class Verdict { kNone, kProblem, kIncomplete, kPart, kReady };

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
  bool reading = false;   // that is a gst-launch command: it can be given up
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

#endif  // GPS_COMMANDS_COMMANDS_H_
