// elementflow.h – custom elements made, built and installed from the window.
// Secret (C37, the window): what is asked (the kind a new element starts as,
// which one to build), that a new one opens in the desktop's editor and is
// built, installed and tried at once, how forge.workshop runs off the GUI
// thread and is stopped, and where what it says is shown: the compiler's lines
// in a Log, the outcome there and in the status bar, a failure as an error.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_ELEMENTFLOW_ELEMENTFLOW_H_
#define GPS_V3_UI_ELEMENTFLOW_ELEMENTFLOW_H_

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QObject>
#include <QPointer>

#include "engine/api/api.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "qtui/background.h"
#include "qtui/prompt.h"

namespace gps::ui {

class LogPane;

class ElementFlow {
 public:
  struct Hooks {
    std::function<void(int)> busy;  // +1 while it builds, -1 after
    std::function<void(const std::string&)> say;
    std::function<LogPane&(const std::string& id)> log;  // its build's lines
    std::function<void()> installed;  // the catalog knows another factory
    std::function<void(const std::string& id)> open;  // in its studio
    std::function<void(const std::string& id, const forge::BuildReport&)> built;
    // Installed and played on a test picture (forge.trial), if its kind has
    // one.
    std::function<void(const std::string& id, const forge::Trial&)> tried;
  };
  // engine: Install refreshes its catalog, which looks for plugins in
  // forge::Binaries(folders.root). background: the window's, which outlives
  // this.
  ElementFlow(engine::Engine& engine, qtui::Prompt& prompt,
              qtui::Background& background, forge::WorkshopOptions folders,
              Hooks hooks);
  ElementFlow(const ElementFlow&) = delete;
  ElementFlow& operator=(const ElementFlow&) = delete;
  ~ElementFlow() = default;

  void New();    // asked, made, opened; its work begins as a script
  void Open();   // the one asked for
  void Build();  // the one asked for: built, installed and tried
  void Build(const std::string& id);
  void Cancel();
  // Those with their source here, by id.
  std::vector<forge::Entry> Editable() const;
  forge::Workshop& workshop() { return workshop_; }
  bool building() const { return building_; }

 private:
  // One of the editable, or nullopt: none was chosen, or there is none.
  std::optional<std::string> Ask(const char* title, const char* label);
  void Line(const std::string& line);  // in the Log, if it is still there

  qtui::Prompt& prompt_;
  qtui::Background& background_;
  Hooks hooks_;
  engine::Engine& engine_;
  forge::Workshop workshop_;
  std::unique_ptr<QObject> receiver_;  // the lines come to it: gone with this
  QPointer<LogPane> log_;              // a tab's: it may go while it builds
  bool building_ = false;
  std::shared_ptr<std::atomic<bool>> stop_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_ELEMENTFLOW_ELEMENTFLOW_H_
