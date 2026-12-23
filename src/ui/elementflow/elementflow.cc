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
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "forge/trial/trial.h"
#include "forge/workshop/workshop.h"
#include "identifier/identifier.h"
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
  forge::BuildReport report;
  forge::Installation installation;
  std::optional<forge::Trial> trial;  // none: its kind has no picture
};

}  // namespace

ElementFlow::ElementFlow(engine::Engine& engine, qtui::Prompt& prompt,
                         qtui::Background& background,
                         forge::WorkshopOptions folders, Hooks hooks)
    : prompt_(prompt),
      background_(background),
      hooks_(std::move(hooks)),
      engine_(engine),
      workshop_(engine, std::move(folders)),
      receiver_(std::make_unique<QObject>()) {}

void ElementFlow::New() {
  std::vector<std::string> kinds;
  for (const Kind& k : kKinds) kinds.emplace_back(k.name);
  const std::optional<qtui::ElementAnswer> answer = prompt_.AskElement(kinds);
  if (!answer) return;
  // "Red Mirror" is a fine answer: what pipelines call it is made from it.
  const std::string id = Identifier(answer->id, "my_");
  const auto kind = static_cast<size_t>(answer->kind);
  const auto made = workshop_.Create(
      forge::Starter(id, answer->name,
                     kind < kKinds.size() ? kKinds[kind].archetype
                                          : forge::Archetype::kVideoFilter));
  if (const auto* why = std::get_if<std::string>(&made)) {
    prompt_.ShowError(*why);
    return;
  }
  // Blocks to begin with, where the studio has them for the kind.
  const forge::Spec& spec = std::get<forge::Entry>(made).spec;
  if (const std::string script = forge::StarterScript(spec); !script.empty()) {
    const auto written = workshop_.SetScript(id, script);
    if (written.status != "ok") prompt_.ShowError(written.message);
  }
  hooks_.open(id);
}

std::vector<forge::Entry> ElementFlow::Editable() const {
  std::vector<forge::Entry> all = workshop_.List();
  std::erase_if(all, [](const forge::Entry& e) { return e.binary_only; });
  return all;
}

std::optional<std::string> ElementFlow::Ask(const char* title,
                                            const char* label) {
  std::vector<std::string> ids;
  for (const forge::Entry& e : Editable()) ids.push_back(e.spec.id);
  if (ids.empty()) {
    prompt_.ShowError(
        "There is no custom element yet: Elements > New Custom Element makes "
        "one.");
    return std::nullopt;
  }
  return prompt_.AskChoice(title, label, ids);
}

void ElementFlow::Open() {
  if (const auto id = Ask("Edit Custom Element", "The element to edit")) {
    hooks_.open(*id);
  }
}

void ElementFlow::Build() {
  if (const auto id = Ask("Build Custom Element", "The element to build")) {
    Build(*id);
  }
}

void ElementFlow::Cancel() {
  if (stop_) *stop_ = true;
}

void ElementFlow::Build(const std::string& id) {
  if (building_) return;
  log_ = &hooks_.log(id);
  log_->Clear();
  Line("Building the custom element " + id);
  auto outcome = std::make_shared<Outcome>();
  auto stop = stop_ = std::make_shared<std::atomic<bool>>(false);
  building_ = true;
  hooks_.busy(+1);
  background_.Run(
      [this, id, outcome, stop, receiver = receiver_.get()] {
        outcome->report = workshop_.Build(
            id,
            [this, receiver](const std::string& line) {  // as they come
              QMetaObject::invokeMethod(
                  receiver, [this, line] { Line(line); }, Qt::QueuedConnection);
            },
            [stop] { return stop->load(); });
        if (!outcome->report.ok) {
          outcome->why = outcome->report.message;
          return;
        }
        auto installed = workshop_.Install(id);
        if (auto* why = std::get_if<std::string>(&installed)) {
          outcome->why = *why;
          return;
        }
        outcome->installation = std::get<forge::Installation>(installed);
        for (const forge::Entry& e : workshop_.List()) {
          if (e.spec.id != id || forge::WhyNoTrial(e.spec)) continue;
          outcome->trial =
              forge::Try(engine_, e, [stop] { return stop->load(); });
        }
      },
      [this, id, outcome, stop] {
        building_ = false;
        hooks_.busy(-1);
        if (!*stop) hooks_.built(id, outcome->report);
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
        if (!outcome->trial) return;
        for (const std::string& line : outcome->trial->lines) Line(line);
        Line("Played on a test picture: " + forge::Summary(*outcome->trial));
        hooks_.tried(id, *outcome->trial);
      });
}

void ElementFlow::Line(const std::string& line) {
  if (log_) log_->Append(line);
}

}  // namespace gps::ui
