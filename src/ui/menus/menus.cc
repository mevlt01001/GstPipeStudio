// menus.cc – see menus.h.
// SPDX-License-Identifier: MIT
#include "ui/menus/menus.h"

#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <QAction>
#include <QActionGroup>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QString>
#include <QWidget>
#include <Qt>

#include "commands/commands.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

using commands::Command;

enum class Part { kLine, kRecent, kTheme, kAi };  // what is no command

struct Menu {
  const char* title;
  std::vector<std::variant<Command, Part>> parts;
};

// The menus, as they are read. A new command: its words in `commands`, its
// place here.
const std::vector<Menu>& Table() {
  static const std::vector<Menu> kMenus{
      {"&File",
       {Command::kNew,         Command::kOpen,     Part::kRecent,
        Command::kSave,        Command::kSaveAs,   Command::kSaveTemplate,
        Command::kHistory,     Part::kLine,        Command::kNewProject,
        Command::kOpenProject, Part::kLine,        Command::kImport,
        Command::kExport,      Part::kLine,        Command::kSavePicture,
        Command::kCopyLaunch,  Command::kCopyLink, Part::kLine,
        Command::kCloseTab,    Command::kQuit}},
      {"&Edit",
       {Command::kUndo, Command::kRedo, Part::kLine, Command::kCut,
        Command::kCopy, Command::kPaste, Command::kDuplicate, Command::kDelete,
        Part::kLine, Command::kSelectAll, Command::kFind, Part::kLine,
        Command::kSettings}},
      {"&Pipeline",
       {Command::kValidate, Command::kRun, Command::kStop, Part::kLine,
        Command::kArrange, Command::kSetOutside, Part::kLine, Command::kAskAi}},
      {"E&lements",
       {Command::kNewElement, Command::kOpenElement, Command::kBuildElement}},
      {"&View",
       {Command::kPalette, Command::kTogglePane, Command::kActivity,
        Part::kLine, Command::kZoomIn, Command::kZoomOut, Command::kActualSize,
        Command::kFit, Part::kLine, Command::kNextTab, Command::kPreviousTab,
        Part::kLine, Part::kTheme, Part::kAi}},
      {"&Help",
       {Command::kGuide, Command::kExample, Command::kShortcuts, Part::kLine,
        Command::kMissing, Command::kReport, Part::kLine, Command::kLicenses,
        Command::kAbout}},
  };
  return kMenus;
}

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

}  // namespace

Menus::Menus(QWidget* window)
    : QObject(window),
      bar_(new QMenuBar),
      recent_(new QMenu("Open &Recent", window)),
      theme_(new QMenu("&Theme", window)),
      ai_(new QAction("Let AI &Clients Work Here", window)) {
  for (const Command c : commands::All()) {
    const commands::CommandText text = commands::TextOf(c);
    auto* a = new QAction(Q(text.text), window);
    a->setShortcuts(QKeySequence::listFromString(Q(text.keys)));
    connect(a, &QAction::triggered, this, [this, c] { emit Wanted(c); });
    actions_[c] = a;
  }
  // On the canvas it is the canvas's own key; in a field, the field's.
  actions_[Command::kDelete]->setShortcutContext(Qt::WidgetShortcut);

  auto* group = new QActionGroup(this);
  for (const auto& [scheme, text] :
       {std::pair{qtui::Scheme::kSystem, "As the &Desktop"},
        std::pair{qtui::Scheme::kDark, "D&ark"},
        std::pair{qtui::Scheme::kLight, "&Light"}}) {
    QAction* a = theme_->addAction(text);
    a->setCheckable(true);
    group->addAction(a);
    connect(a, &QAction::triggered, this,
            [this, s = scheme] { emit SchemeWanted(s); });
    schemes_[scheme] = a;
  }
  ShowScheme(qtui::Scheme::kSystem);
  ai_->setCheckable(true);
  ai_->setToolTip(
      "Claude Code and others change the pipeline in front; each change can "
      "be undone");
  connect(ai_, &QAction::triggered, this,
          [this](bool on) { emit AiWanted(on); });
  ShowRecent({});

  for (const Menu& m : Table()) {
    QMenu* menu = bar_->addMenu(m.title);
    menu->setToolTipsVisible(true);
    for (const auto& part : m.parts) {
      if (const auto* command = std::get_if<Command>(&part)) {
        menu->addAction(actions_.at(*command));
        continue;
      }
      switch (std::get<Part>(part)) {
        case Part::kLine:
          menu->addSeparator();
          break;
        case Part::kRecent:
          menu->addMenu(recent_);
          break;
        case Part::kTheme:
          menu->addMenu(theme_);
          break;
        case Part::kAi:
          menu->addAction(ai_);
          break;
      }
    }
  }
}

QAction* Menus::action(Command command) const { return actions_.at(command); }

QMenu* Menus::Named(const QString& title) const {
  for (const QAction* a : bar_->actions()) {
    if (a->text().remove('&') == title) return a->menu();
  }
  return nullptr;
}

void Menus::Refresh(const commands::State& state) {
  for (const auto& [command, a] : actions_) {
    const std::string why = commands::WhyOff(command, state);
    a->setEnabled(why.empty());
    const std::string_view tip = commands::TextOf(command).tip;
    a->setToolTip(!why.empty()   ? Q(why)
                  : !tip.empty() ? Q(tip)
                                 : a->text().remove('&').remove("…"));
  }
}

void Menus::ShowRecent(const std::vector<std::string>& paths) {
  recent_->clear();
  for (const std::string& path : paths) {
    QAction* a = recent_->addAction(Q(path).replace("&", "&&"));
    connect(a, &QAction::triggered, this,
            [this, p = path] { emit OpenWanted(p); });
  }
  recent_->setEnabled(!paths.empty());
}

void Menus::ShowScheme(qtui::Scheme scheme) {
  schemes_.at(scheme)->setChecked(true);
}

qtui::Scheme Menus::ShownScheme() const {
  for (const auto& [scheme, a] : schemes_) {
    if (a->isChecked()) return scheme;
  }
  return qtui::Scheme::kSystem;
}

QAction* Menus::SchemeAction(qtui::Scheme scheme) const {
  return schemes_.at(scheme);
}

}  // namespace gps::ui
