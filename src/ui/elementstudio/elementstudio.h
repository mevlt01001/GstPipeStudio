// elementstudio.h – a custom element made by hand, in a tab.
// Secret: how the four views of one C++ file, its blocks, its script, its parts
// and itself, follow each other. The file is the base: what is written in any
// view is written there (forge.workshop), and every view is read from it. The
// script's editor holds the one text the blocks and the script share, and its
// one undo.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_ELEMENTSTUDIO_ELEMENTSTUDIO_H_
#define GPS_UI_ELEMENTSTUDIO_ELEMENTSTUDIO_H_

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <QFileSystemWatcher>
#include <QTimer>
#include <QWidget>

#include "doc/panechoice/panechoice.h"
#include "doc/standing/standing.h"
#include "forge/draft/draft.h"
#include "forge/spec/spec.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "wire/wire.h"

class QLabel;
class QListWidget;
class QStackedWidget;
class QToolButton;

namespace gps::ui {

class BlockPalette;
class BlocksView;
class CodeView;
class DefinitionForm;
class Dock;
class LogPane;
class PartsView;
class ProblemsPane;
class TrialView;
class WayView;

class ElementStudio : public QWidget {
  Q_OBJECT

 public:
  enum class View { kBlocks, kScript, kParts, kCpp };
  struct Shared {  // the window's; they outlive it
    forge::Workshop& workshop;
    qtui::Background& background;
    qtui::Prompt& prompt;
  };
  ElementStudio(Shared shared, std::string id);
  ElementStudio(const ElementStudio&) = delete;
  ElementStudio& operator=(const ElementStudio&) = delete;
  ~ElementStudio() override;  // its compiler check stopped

  const std::string& id() const { return id_; }
  std::string name() const;  // its long name, or its id
  // Something written here could not go into the file: Problems says why.
  bool unwritten() const { return draft_.stuck(); }
  bool idle() const;   // nothing is due or checked in the background
  int errors() const;  // the script's and the compiler's

  void ShowView(View view);
  void Write();     // what was typed, into the file now
  void Check();     // the C++, by the compiler, in the background
  void Build();     // wanted, when all that was written is in the file
  bool AskLeave();  // true: it may go
  bool CanUndo() const;
  bool CanRedo() const;
  void Undo();
  void Redo();
  void SetBuilding(bool building);
  void Built(const forge::BuildReport& report);
  void Tried(const forge::Trial& trial);  // shown: the picture before, after
  doc::Standing Standing() const;
  void TogglePane();  // the one under it: open or closed

  Dock& dock() const { return *dock_; }
  LogPane& output() const { return *output_; }
  BlocksView& blocks() const { return *blocks_; }
  CodeView& script() const { return *script_; }
  PartsView& file() const { return *file_; }
  PartsView& cards() const { return *cards_; }
  WayView& way() const { return *way_; }
  TrialView& Result() const { return *result_; }
  DefinitionForm& form() const { return *form_; }

 signals:
  void StateChanged();  // its name, its problems, what can be undone
  void BuildWanted();
  void CancelWanted();  // the build
  void UseWanted();     // the element, in a pipeline of its own

 private:
  struct Problem {
    bool error = true;
    std::string message, fix;
    int line = 0, column = 0;  // the script's; 0: not from it
    std::string part;          // or the C++ part's
    int part_line = 0;
    std::vector<std::pair<std::string, std::function<void()>>> ways =
        {};  // out
  };

  QWidget* Bar();
  QWidget* Left();
  QWidget* Middle();
  QWidget* Right();
  void Connect();

  void Load();  // all of it from the file
  void ShowWords(const std::string& script);
  void ReadScript();  // the script as it stands: its problems, its C++
  void ShowParts();   // the file's parts, as they are now
  void ShowSpec();    // what the definition says
  void ShowProblems();
  void ShowState();
  void ChoosePane(const std::function<void(doc::PaneChoice&)>& what);
  void Choose(int line);  // the script's, in every view
  void Go(const Problem& problem);
  void WriteDraft();  // what is held, and all of it read again if need be
  std::vector<Problem> FileProblems();  // between what is held and the file
  void Repair();                        // the file's own parts
  CodeView* Written() const;            // the hole being written in, or nullptr
  void Apply();                         // the definition as the form has it
  void BeginScript();  // the work in blocks, in place of its C++
  void LeaveScript();  // the work in C++, from what the script made
  void Refused(const std::string& why);
  void Changed();      // the script was edited
  void Watch();        // the file, also when it was written anew
  void FileChanged();  // by another program

  Shared shared_;
  std::string id_;
  forge::Spec spec_;
  std::string path_;  // the C++ file
  forge::Draft draft_;
  std::vector<std::string> changed_;  // the file's own parts, by hand
  std::string unread_;                // why there are no parts to show
  bool scripted_ = false;
  bool old_ = false;  // made before its C++ was in parts: one hole, all of it
  View view_ = View::kBlocks;
  int line_ = 0;  // chosen, the script's
  bool choosing_ = false;
  bool script_ok_ = true;
  bool building_ = false;
  std::vector<int> lines_;  // of the generated C++, the script's
  int work_lines_ = 0;      // of the work hole
  std::vector<Problem> script_problems_, compiler_problems_;
  std::vector<Problem> listed_;  // all of them, as Problems lists them
  std::string compiler_said_;    // why it could not check
  std::shared_ptr<std::atomic<bool>> checking_;  // its stop; none: idle
  bool check_again_ = false;

  std::map<View, QToolButton*> views_;
  QToolButton *check_, *build_;
  BlockPalette* palette_;
  QListWidget* outline_;
  QStackedWidget *left_, *pages_, *right_;
  QLabel* banner_;  // over the blocks: the script cannot be read
  BlocksView* blocks_;
  CodeView* script_;
  QLabel* made_title_;
  CodeView* made_;  // the C++ the script becomes
  PartsView *cards_, *file_;
  QLabel* start_text_;
  QToolButton* start_;
  WayView* way_;
  QLabel* definition_;
  DefinitionForm* form_;
  ProblemsPane* problems_;
  LogPane* output_;
  TrialView* result_;
  Dock* dock_;  // the work, and what is said of it under it
  doc::PaneChoice pane_;
  bool asked_ = false;  // for the check that runs, by the user
  QTimer read_timer_, holes_timer_, check_timer_, file_timer_;
  QFileSystemWatcher watcher_;
};

}  // namespace gps::ui

#endif  // GPS_UI_ELEMENTSTUDIO_ELEMENTSTUDIO_H_
