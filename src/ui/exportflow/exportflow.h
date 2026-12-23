// exportflow.h – the open document made into a shared library, from the
// window.
// Secret (C37, the window): what is asked before (qtui::Prompt::AskPackage),
// how ship.package runs off the GUI thread and is stopped, and where what it
// says is shown: the compiler's lines in the Log, the outcome there and in the
// status bar, a failure as an error.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_EXPORTFLOW_EXPORTFLOW_H_
#define GPS_V3_UI_EXPORTFLOW_EXPORTFLOW_H_

#include <atomic>
#include <functional>
#include <memory>
#include <string>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ship/package/package.h"

class QTabWidget;

namespace gps::ui {

class LogPane;

class ExportFlow {
 public:
  struct Folders {        // absolute
    std::string kit;      // ship::Places::kit
    std::string plugins;  // the custom elements' (forge.store); "": none
  };
  struct Hooks {
    std::function<void(int)> busy;  // +1 while it packages, -1 after
    std::function<void(const std::string&)> say;
  };
  // The Log is a tab of panes.
  ExportFlow(const doc::Session& session, engine::Catalog& catalog,
             qtui::Prompt& prompt, qtui::Background& background,
             QTabWidget& panes, LogPane& log, Folders folders, Hooks hooks);
  ExportFlow(const ExportFlow&) = delete;
  ExportFlow& operator=(const ExportFlow&) = delete;
  ~ExportFlow() = default;

  void Export();  // asks, then packages Session::Plan() in the background
  void Cancel();  // the folder stays as it was
  bool exporting() const { return exporting_; }

 private:
  void Ended(const ship::Outcome& outcome);

  const doc::Session& session_;
  engine::Catalog& catalog_;
  qtui::Prompt& prompt_;
  qtui::Background& background_;
  QTabWidget& panes_;
  LogPane& log_;
  Folders folders_;
  Hooks hooks_;
  bool exporting_ = false;
  std::shared_ptr<std::atomic<bool>> stop_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_EXPORTFLOW_EXPORTFLOW_H_
