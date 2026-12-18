// exportflow.cc – see exportflow.h.
// SPDX-License-Identifier: MIT
#include "ui/exportflow/exportflow.h"

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QMetaObject>
#include <QTabWidget>
#include <Qt>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "forge/store/store.h"
#include "model/plan/plan.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ship/package/package.h"
#include "ui/panes/logpane.h"

namespace gps::ui {
namespace {

// The document's file name without its extension, and its folder.
std::pair<std::string, std::string> StemAndFolder(const std::string& path) {
  if (path.empty()) return {"pipeline", ""};
  const size_t slash = path.rfind('/');
  const std::string file = path.substr(slash + 1);
  return {file.substr(0, file.rfind('.')), path.substr(0, slash)};
}

}  // namespace

ExportFlow::ExportFlow(const doc::Session& session, engine::Catalog& catalog,
                       qtui::Prompt& prompt, qtui::Background& background,
                       QTabWidget& panes, LogPane& log, Folders folders,
                       Hooks hooks)
    : session_(session),
      catalog_(catalog),
      prompt_(prompt),
      background_(background),
      panes_(panes),
      log_(log),
      folders_(std::move(folders)),
      hooks_(std::move(hooks)) {}

void ExportFlow::Export() {
  auto plan = session_.Plan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    prompt_.ShowError(*why);
    return;
  }
  const auto [stem, folder] = StemAndFolder(session_.path());
  const std::optional<qtui::PackageAnswer> answer =
      prompt_.AskPackage({ship::NameFor(stem), "", "", folder});
  if (!answer) return;
  auto order = std::make_shared<ship::Order>(
      ship::Order{answer->name,
                  answer->version,
                  answer->description,
                  std::move(std::get<model::Plan>(plan)),
                  {}});
  const ship::Places places{folders_.kit, answer->folder};
  auto outcome = std::make_shared<ship::Outcome>();
  auto stop = stop_ = std::make_shared<std::atomic<bool>>(false);
  log_.Clear();
  log_.Append("Exporting " + answer->name + " to " + answer->folder);
  panes_.setCurrentWidget(&log_);
  exporting_ = true;
  hooks_.busy(+1);
  LogPane* log = &log_;
  background_.Run(
      [this, order, places, outcome, stop, log, plugins = folders_.plugins] {
        if (!plugins.empty()) {
          order->modules = forge::Store(plugins).InstalledModules();
        }
        *outcome = ship::package(
            catalog_, *order, places,
            [log](const std::string& line) {  // the compiler's, as they come
              QMetaObject::invokeMethod(
                  log, [log, line] { log->Append(line); },
                  Qt::QueuedConnection);
            },
            [stop] { return stop->load(); });
      },
      [this, outcome] {
        exporting_ = false;
        hooks_.busy(-1);
        Ended(*outcome);
      });
}

void ExportFlow::Cancel() {
  if (stop_) *stop_ = true;
}

void ExportFlow::Ended(const ship::Outcome& outcome) {
  if (!outcome.package) {
    log_.Append(outcome.message);
    if (stop_ && *stop_) {
      hooks_.say(outcome.message);  // asked for: not an error
    } else {
      prompt_.ShowError(outcome.message);
    }
    return;
  }
  log_.Append("Made " + outcome.package->library);
  log_.Append("Guide " + outcome.package->guide);
  hooks_.say("Exported " + outcome.package->library);
}

}  // namespace gps::ui
