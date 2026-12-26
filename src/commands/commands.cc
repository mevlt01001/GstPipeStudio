// commands.cc – see commands.h.
// SPDX-License-Identifier: MIT
#include "commands/commands.h"

#include <array>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

namespace gps::commands {
namespace {

constexpr std::array kAll = {
    Command::kNew,         Command::kOpen,         Command::kSave,
    Command::kSaveAs,      Command::kSaveTemplate, Command::kNewProject,
    Command::kOpenProject, Command::kHistory,      Command::kImport,
    Command::kExport,      Command::kCloseTab,     Command::kNewElement,
    Command::kOpenElement, Command::kBuildElement, Command::kQuit,
    Command::kUndo,        Command::kRedo,         Command::kCut,
    Command::kCopy,        Command::kPaste,        Command::kDuplicate,
    Command::kDelete,      Command::kSelectAll,    Command::kFind,
    Command::kArrange,     Command::kSetOutside,   Command::kValidate,
    Command::kRun,         Command::kStop,         Command::kSettings,
    Command::kPalette,     Command::kTogglePane,   Command::kZoomIn,
    Command::kZoomOut,     Command::kActualSize,   Command::kFit,
    Command::kNextTab,     Command::kPreviousTab,  Command::kGuide,
    Command::kExample,     Command::kShortcuts,    Command::kMissing,
    Command::kReport,      Command::kLicenses,     Command::kAbout,
    Command::kActivity,    Command::kSavePicture,  Command::kCopyLaunch,
    Command::kCopyLink,    Command::kAskAi,
};

// The first reason that is not "".
std::string FirstOf(std::initializer_list<std::string_view> reasons) {
  for (std::string_view r : reasons) {
    if (!r.empty()) return std::string(r);
  }
  return "";
}

std::string_view If(bool off, std::string_view why) { return off ? why : ""; }

std::string_view Engine(const State& s) {
  return If(!s.engine_ready, "GStreamer is not ready");
}

// The document may not change: a run plays it, or a background job is on it.
std::string_view Edit(const State& s) {
  if (s.running) return "Stop the run to edit";
  return If(s.busy, "Wait a moment: the studio is at work");
}

// Check and Run play the document.
std::string Play(const State& s) {
  return FirstOf({Engine(s), If(s.running, "It is running already"),
                  If(s.busy, "Wait a moment: the studio is at work"),
                  If(s.validating, "It is being checked"),
                  If(s.empty, "Nothing here yet: add an element first")});
}

// What is done to a pipeline needs one in front.
std::string_view Studio(const State& s) {
  return If(s.in_studio,
            "A custom element is open here: go to a pipeline's tab");
}

std::string_view VerdictWhy(Verdict v) {
  switch (v) {
    case Verdict::kNone:
      return "Not checked yet: press Check first";
    case Verdict::kProblem:
      return "The check found a problem: see Problems below";
    case Verdict::kIncomplete:
      return "Not finished: an output goes nowhere. Click the + beside it to "
             "choose what comes next";
    case Verdict::kPart:
      return "This is a part: link a source to it first, where pictures or "
             "sound come from";
    case Verdict::kReady:
      return "";
  }
  return "";
}

}  // namespace

std::span<const Command> All() { return kAll; }

CommandText TextOf(Command command) {
  switch (command) {
    case Command::kNew:
      return {"&New", "Ctrl+N"};
    case Command::kOpen:
      return {"&Open…", "Ctrl+O"};
    case Command::kSave:
      return {"&Save", "Ctrl+S"};
    case Command::kSaveAs:
      return {"Save &as…", "Ctrl+Shift+S"};
    case Command::kSaveTemplate:
      return {"Save as &template…", "Ctrl+G",
              "Keeps this pipeline to be used as one box in others"};
    case Command::kNewProject:
      return {"New Pro&ject…", "Ctrl+Shift+N",
              "A folder that keeps the pipelines of one job together"};
    case Command::kOpenProject:
      return {"Open Projec&t…", "Ctrl+Shift+O",
              "Shows a folder's pipelines on the left"};
    case Command::kHistory:
      return {"Version &History", "Ctrl+H",
              "What each save went over, and the way back to it"};
    case Command::kActivity:
      return {"&AI Activity", "",
              "What AI helpers did on this computer, the newest first"};
    case Command::kImport:
      return {"New from &gst-launch…", "Ctrl+Shift+I",
              "Draws the pipeline of a gst-launch-1.0 command"};
    case Command::kExport:
      return {"&Export Shared Library…", "Ctrl+E",
              "Makes the pipeline a library that other programs load"};
    case Command::kSavePicture:
      return {"Save as Pi&cture…", "",
              "Draws the pipeline into a file, for a page or a message"};
    case Command::kCopyLaunch:
      return {"Copy as gst-la&unch", "Ctrl+Shift+C",
              "The gst-launch-1.0 command that plays this pipeline"};
    case Command::kCopyLink:
      return {"Copy a &Link to It", "",
              "Who opens the link sees the pipeline in a browser. It is in the "
              "link itself: nothing is sent"};
    case Command::kCloseTab:
      return {"&Close Tab", "Ctrl+W"};
    case Command::kNewElement:
      return {"&New Custom Element…", "",
              "An element of your own, made of blocks, in a script or in C++"};
    case Command::kOpenElement:
      return {"&Edit Custom Element…", ""};
    case Command::kBuildElement:
      return {"&Build Custom Element…", "Ctrl+B"};
    case Command::kQuit:
      return {"&Quit", "Ctrl+Q"};
    case Command::kUndo:
      return {"&Undo", "Ctrl+Z"};
    case Command::kRedo:
      return {"&Redo", "Ctrl+Shift+Z; Ctrl+Y"};
    case Command::kCut:
      return {"Cu&t", "Ctrl+X"};
    case Command::kCopy:
      return {"&Copy", "Ctrl+C",
              "The selected elements and the links between them, to paste here "
              "or in another tab"};
    case Command::kPaste:
      return {"&Paste", "Ctrl+V",
              "Copied elements, or a gst-launch command or a link: that opens "
              "in a tab of its own"};
    case Command::kDuplicate:
      return {"D&uplicate", "Ctrl+D",
              "The same once more, not linked to the rest"};
    case Command::kSelectAll:
      return {"Select &All", "Ctrl+A"};
    case Command::kSettings:
      return {"Se&ttings…", "Ctrl+,",
              "The theme, and the AI clients that may work here"};
    case Command::kArrange:
      return {"&Arrange the Boxes", "Ctrl+Shift+L",
              "Puts every box back in its place, from sources to sinks"};
    case Command::kFind:
      return {"&Find in the Pipeline…", "Ctrl+F",
              "Lights the elements whose name or values have what you type"};
    case Command::kSetOutside:
      return {"Set from &Outside…", "",
              "What can be set when the pipeline is run or used as a template"};
    case Command::kAskAi:
      return {"As&k AI about It…", "",
              "Opens Claude with a question about this pipeline. You read it "
              "before you send it"};
    case Command::kPalette:
      return {"&Search Commands and Elements…", "Ctrl+K"};
    case Command::kTogglePane:
      return {"Open or Close the &Pane Below", "Ctrl+J"};
    case Command::kZoomIn:
      return {"Zoom &In", "Ctrl+=; Ctrl++"};
    case Command::kZoomOut:
      return {"Zoom &Out", "Ctrl+-"};
    case Command::kActualSize:
      return {"&Actual Size", "Ctrl+0"};
    case Command::kFit:
      return {"&Fit the Pipeline", "Ctrl+9"};
    case Command::kNextTab:
      return {"&Next Tab", "Ctrl+Tab; Ctrl+PgDown"};
    case Command::kPreviousTab:
      return {"P&revious Tab", "Ctrl+Shift+Tab; Ctrl+PgUp"};
    case Command::kDelete:
      return {"De&lete", "Del"};
    case Command::kValidate:
      return {"&Check", "Ctrl+R; F5",
              "Looks whether every element is there and fits the next. Nothing "
              "is shown or played"};
    case Command::kRun:
      return {"&Run", "Ctrl+Return", "Plays the pipeline"};
    case Command::kStop:
      return {"S&top", "Shift+F5", "Ends the run"};
    case Command::kGuide:
      return {"The &Guide", "F1", "The website's pages, in your browser"};
    case Command::kExample:
      return {"Open an &Example…", "",
              "Pipelines that come with GstPipeStudio, to play and change"};
    case Command::kShortcuts:
      return {"&Keyboard Shortcuts…", ""};
    case Command::kMissing:
      return {"What Is &Missing Here?…", "",
              "What most people need and this computer does not have, and the "
              "command that installs it"};
    case Command::kReport:
      return {"&Report a Problem…", "",
              "Writes a report; you read it before it is sent"};
    case Command::kLicenses:
      return {"&Licences…", ""};
    case Command::kAbout:
      return {"&About GstPipeStudio…", ""};
  }
  return {};
}

std::string WhyOff(Command command, const State& s) {
  switch (command) {
    case Command::kNew:  // into a tab of its own
    case Command::kOpen:
    case Command::kNewProject:
    case Command::kOpenProject:
    case Command::kOpenElement:
    case Command::kSettings:
    case Command::kPalette:
    case Command::kTogglePane:
    case Command::kNextTab:
    case Command::kPreviousTab:
    case Command::kGuide:
    case Command::kExample:
    case Command::kShortcuts:
    case Command::kMissing:
    case Command::kReport:
    case Command::kLicenses:
    case Command::kAbout:
      return "";
    case Command::kHistory:
    case Command::kActivity:
    case Command::kSetOutside:
    case Command::kZoomIn:
    case Command::kZoomOut:
    case Command::kActualSize:
      return std::string(Studio(s));
    case Command::kSave:  // also with nothing changed: it writes
      return s.in_studio ? "" : std::string(Edit(s));
    case Command::kSaveAs:
      return FirstOf({Studio(s), Edit(s)});
    case Command::kNewElement:
    case Command::kBuildElement:
      return FirstOf(
          {Engine(s), If(s.building, "A custom element is being built")});
    case Command::kCloseTab:
      if (s.in_studio) return "";
      return FirstOf(
          {If(s.running, "Stop the run to close it"),
           If(s.busy && !s.reading, "Wait a moment: the studio is at work")});
    case Command::kSaveTemplate:
      return FirstOf({Studio(s), Edit(s),
                      If(s.empty, "Nothing here yet: add an element first")});
    case Command::kImport:  // into a tab of its own
      return std::string(Engine(s));
    case Command::kQuit:
      return "";
    case Command::kUndo:
      return FirstOf(
          {s.in_studio ? "" : Edit(s), If(!s.can_undo, "Nothing to undo")});
    case Command::kRedo:
      return FirstOf(
          {s.in_studio ? "" : Edit(s), If(!s.can_redo, "Nothing to redo")});
    case Command::kCut:
    case Command::kDuplicate:
      return FirstOf(
          {Studio(s), Edit(s), If(!s.has_box, "No element is selected")});
    case Command::kCopy:  // changes nothing: also while it runs
      return FirstOf({Studio(s), If(!s.has_box, "No element is selected")});
    case Command::kPaste:
      return FirstOf({Studio(s), Edit(s)});
    case Command::kAskAi:
    case Command::kSelectAll:
    case Command::kFind:
    case Command::kFit:
    case Command::kSavePicture:
    case Command::kCopyLaunch:
    case Command::kCopyLink:
      return FirstOf(
          {Studio(s), If(s.empty, "Nothing here yet: add an element first")});
    case Command::kArrange:  // no change of the document
      return FirstOf({Studio(s), If(!s.by_hand, "No box was moved by hand")});
    case Command::kDelete:
      return FirstOf(
          {Studio(s), Edit(s), If(!s.has_selection, "Nothing is selected")});
    case Command::kValidate:
      return FirstOf({Studio(s), Play(s)});
    case Command::kRun:
      return FirstOf({Studio(s), Play(s), VerdictWhy(s.verdict)});
    case Command::kExport:  // The host supplies or receives the missing end.
      if (s.verdict == Verdict::kPart || s.verdict == Verdict::kIncomplete) {
        return FirstOf({Studio(s), Play(s)});
      }
      return FirstOf({Studio(s), Play(s), VerdictWhy(s.verdict)});
    case Command::kStop:
      return std::string(If(!s.running, "The pipeline is not running"));
  }
  return "";
}

}  // namespace gps::commands
