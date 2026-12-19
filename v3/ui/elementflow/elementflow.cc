// elementflow.cc – see elementflow.h.
// SPDX-License-Identifier: MIT
#include "ui/elementflow/elementflow.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QMetaObject>
#include <QObject>
#include <Qt>

#include "engine/api/api.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/workshop/workshop.h"
#include "qtui/background.h"
#include "qtui/prompt.h"
#include "ui/panes/logpane.h"

namespace gps::ui {
namespace {

struct Kind {
  const char* name;
  forge::Archetype archetype;
};
constexpr std::array kKinds = {
    Kind{"Video filter", forge::Archetype::kVideoFilter},
    Kind{"Audio filter", forge::Archetype::kAudioFilter},
    Kind{"Transform (any caps in and out)", forge::Archetype::kTransform},
    Kind{"Source (video)", forge::Archetype::kSource},
    Kind{"Sink (video)", forge::Archetype::kSink},
    Kind{"General element", forge::Archetype::kGeneralElement},
};

// The outcome of a build and an install, off the GUI thread.
struct Outcome {
  std::string why;  // "" when installed
  forge::Installation installation;
};

}  // namespace

ElementFlow::ElementFlow(engine::Catalog& catalog, qtui::Prompt& prompt,
                         qtui::Background& background,
                         forge::WorkshopOptions folders, Hooks hooks)
    : prompt_(prompt),
      background_(background),
      hooks_(std::move(hooks)),
      workshop_(catalog, std::move(folders)),
      receiver_(std::make_unique<QObject>()) {}

void ElementFlow::New() {
  std::vector<std::string> kinds;
  for (const Kind& k : kKinds) kinds.emplace_back(k.name);
  const std::optional<qtui::ElementAnswer> answer = prompt_.AskElement(kinds);
  if (!answer) return;
  const auto kind = static_cast<size_t>(answer->kind);
  const auto made = workshop_.Create(
      forge::Starter(answer->id, answer->name,
                     kind < kKinds.size() ? kKinds[kind].archetype
                                          : forge::Archetype::kVideoFilter));
  if (const auto* why = std::get_if<std::string>(&made)) {
    prompt_.ShowError(*why);
    return;
  }
  if (const auto source = workshop_.source(answer->id);
      const auto* file = std::get_if<forge::Source>(&source)) {
    prompt_.ShowFile(file->path);
  }
  BuildAndInstall(answer->id);
}

void ElementFlow::Build() {
  std::vector<std::string> ids;
  for (const forge::Entry& e : workshop_.List()) {
    if (!e.binary_only) ids.push_back(e.spec.id);
  }
  if (ids.empty()) {
    prompt_.ShowError(
        "There is no custom element yet: Elements > New Custom Element makes "
        "one.");
    return;
  }
  if (const auto id = prompt_.AskChoice("Build Custom Element",
                                        "The element to build", ids)) {
    BuildAndInstall(*id);
  }
}

void ElementFlow::Cancel() {
  if (stop_) *stop_ = true;
}

void ElementFlow::BuildAndInstall(const std::string& id) {
  log_ = &hooks_.log();
  log_->Clear();
  Line("Building the custom element " + id);
  auto outcome = std::make_shared<Outcome>();
  auto stop = stop_ = std::make_shared<std::atomic<bool>>(false);
  building_ = true;
  hooks_.busy(+1);
  background_.Run(
      [this, id, outcome, stop, receiver = receiver_.get()] {
        const forge::BuildReport built = workshop_.Build(
            id,
            [this, receiver](const std::string& line) {  // as they come
              QMetaObject::invokeMethod(
                  receiver, [this, line] { Line(line); }, Qt::QueuedConnection);
            },
            [stop] { return stop->load(); });
        if (!built.ok) {
          outcome->why = built.message;
          return;
        }
        auto installed = workshop_.Install(id);
        if (auto* why = std::get_if<std::string>(&installed)) {
          outcome->why = *why;
        } else {
          outcome->installation = std::get<forge::Installation>(installed);
        }
      },
      [this, id, outcome, stop] {
        building_ = false;
        hooks_.busy(-1);
        if (!outcome->why.empty()) {
          Line(outcome->why);
          if (*stop) {
            hooks_.say(outcome->why);  // asked for: not an error
          } else {
            prompt_.ShowError(id + ": " + outcome->why);
          }
          return;
        }
        Line("Installed " + outcome->installation.module);
        hooks_.say("Installed the custom element " + id);
        hooks_.installed();
      });
}

void ElementFlow::Line(const std::string& line) {
  if (log_) log_->Append(line);
}

}  // namespace gps::ui
