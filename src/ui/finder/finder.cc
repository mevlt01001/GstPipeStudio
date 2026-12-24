// finder.cc – see finder.h.
// SPDX-License-Identifier: MIT
#include "ui/finder/finder.h"

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QAction>
#include <QKeySequence>
#include <QObject>
#include <QString>
#include <QWidget>

#include "commands/commands.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "forge/store/store.h"
#include "model/catalog/catalog.h"
#include "model/kind/kind.h"
#include "model/stock/stock.h"
#include "qtui/background.h"
#include "qtui/icons.h"
#include "qtui/theme.h"
#include "ui/document/document.h"
#include "ui/editflow/editflow.h"
#include "ui/elementlist/elementlist.h"
#include "ui/menus/menus.h"
#include "ui/palette/palette.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

PaletteEntry EntryOf(QAction* action, const QString& text) {
  const QString tip = action->toolTip();
  const bool on = action->isEnabled();
  return {.text = text,
          .words = on && tip != text ? tip : "",
          .keys = action->shortcut().toString(QKeySequence::NativeText),
          .why_off = on ? "" : tip,
          .run = [action] { action->trigger(); }};
}

}  // namespace

Finder::Finder(QWidget* window, doc::Library& library,
               qtui::Background& background, Window hooks)
    : QObject(window),
      library_(library),
      background_(background),
      window_(std::move(hooks)),
      list_(new ElementList(window)),
      palette_(new CommandPalette(window)) {
  connect(list_, &ElementList::FactoryAdded, this,
          [this](const std::string& factory) {
            window_.document().edits().AddFactory(factory);
          });
  connect(list_, &ElementList::TemplateAdded, this,
          [this](const std::string& name) {
            window_.document().edits().AddTemplate(name);
          });
}

void Finder::Read(bool ready) {
  own_.clear();
  for (const forge::Entry& e : window_.own()) own_.insert(e.spec.id);
  std::vector<std::string> templates;
  for (const doc::TemplateFile& t :
       window_.document().session().TemplateFiles()) {
    templates.push_back(t.name);
  }
  if (!ready) {
    Stocked({}, templates);
    return;
  }
  auto factories = std::make_shared<std::vector<model::FactoryEntry>>();
  window_.busy(+1);
  background_.Run([this, factories] { *factories = library_.Factories(); },
                  [this, factories, templates] {
                    window_.busy(-1);
                    Stocked(*factories, templates);
                  });
}

void Finder::Stocked(const std::vector<model::FactoryEntry>& factories,
                     const std::vector<std::string>& templates) {
  factories_ = factories;
  stock_ = model::Stock(factories, templates, own_);
  list_->Show(stock_);
}

void Finder::AddElements(std::vector<PaletteEntry>& entries) {
  const QString why =
      window_.can_edit() ? "" : "Not now: stop the pipeline first";
  std::set<std::string> there;  // an everyday one is in two groups
  for (const model::StockGroup& group : stock_.groups()) {
    for (const model::StockItem& item : group.items) {
      const bool is_template = item.kind == model::Kind::kTemplate;
      if (!there.insert((is_template ? "@" : "") + item.name).second) continue;
      entries.push_back(ui::EntryOf(
          item,
          [this, is_template, name = item.name] {
            EditFlow& edits = window_.document().edits();
            is_template ? edits.AddTemplate(name) : edits.AddFactory(name);
          },
          why));
    }
  }
}

void Finder::Ask(const Menus& menus) {
  std::vector<PaletteEntry> entries;
  for (const commands::Command c : commands::All()) {
    if (c == commands::Command::kPalette) continue;  // it is here
    QAction* action = menus.action(c);
    entries.push_back(EntryOf(action, action->text().remove('&').remove("…")));
  }
  for (const qtui::Scheme scheme :
       {qtui::Scheme::kSystem, qtui::Scheme::kDark, qtui::Scheme::kLight}) {
    QAction* action = menus.SchemeAction(scheme);
    entries.push_back(EntryOf(action, "Theme: " + action->text().remove('&')));
    entries.back().words = "How the window looks";
  }
  for (const forge::Entry& e : window_.own()) {
    entries.push_back({.text = "Edit " + Q(e.spec.id),
                       .words = "Your element, in its studio",
                       .run = [this, id = e.spec.id] { window_.edit(id); },
                       .icon = qtui::Icon::kOwn,
                       .ink = qtui::Ink::kAccent});
  }
  AddElements(entries);
  palette_->Open(std::move(entries));
}

void Finder::AskElement() {
  std::vector<PaletteEntry> entries;
  AddElements(entries);
  palette_->Open(std::move(entries), "Which element? Type what it does");
}

void Finder::AskAfter(const std::string& box, const std::string& pad) {
  const auto offer = window_.document().OfferOf(box, pad);
  if (!offer) {
    window_.say("Nothing is known of what comes out of " + box + ".");
    return;
  }
  auto found =
      std::make_shared<std::variant<std::vector<std::string>, std::string>>();
  window_.busy(+1);
  background_.Run(
      [this, found, caps = *offer] { *found = library_.Compatible(caps); },
      [this, found, box, pad, asked = window_.document().serial()] {
        window_.busy(-1);
        if (const auto* why = std::get_if<std::string>(&*found)) {
          window_.say(*why);
          return;
        }
        // Gone on to another meanwhile.
        if (asked != window_.document().serial() || !window_.can_edit()) return;
        std::vector<PaletteEntry> entries;
        for (const model::StockItem& item :
             stock_.Of(std::get<std::vector<std::string>>(*found))) {
          entries.push_back(
              ui::EntryOf(item, [this, name = item.name, box, pad] {
                window_.document().edits().AddAfter(name, box, pad, false);
              }));
        }
        palette_->Open(std::move(entries), "What comes after " + Q(box) + "?");
      });
}

}  // namespace gps::ui
