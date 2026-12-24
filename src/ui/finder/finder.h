// finder.h – finds a command, an element or a template, and does it.
// Secret: where they come from (GStreamer's elements, the templates beside the
// pipeline in front, the user's own elements), that they are read off the GUI
// thread, and what is asked where: the list on the left, the palette over the
// window, or only what fits behind a pad.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_FINDER_FINDER_H_
#define GPS_UI_FINDER_FINDER_H_

#include <functional>
#include <set>
#include <string>
#include <vector>

#include <QObject>

#include "doc/library/library.h"
#include "forge/store/store.h"
#include "model/catalog/catalog.h"
#include "model/stock/stock.h"
#include "qtui/background.h"
#include "ui/palette/palette.h"

class QWidget;

namespace gps::ui {

class Document;
class ElementList;
class Menus;

class Finder : public QObject {
  Q_OBJECT

 public:
  struct Window {                         // what is asked of it
    std::function<Document&()> document;  // in front, or the last that was
    std::function<bool()> can_edit;       // now
    std::function<void(int)> busy;
    std::function<void(const std::string&)> say;
    std::function<std::vector<forge::Entry>()> own;   // the user's elements
    std::function<void(const std::string& id)> edit;  // one of those
  };
  // background: the window's, which outlives this.
  Finder(QWidget* window, doc::Library& library, qtui::Background& background,
         Window hooks);

  ElementList& list() const { return *list_; }  // who shows it owns it
  CommandPalette& palette() const { return *palette_; }
  const std::set<std::string>& own() const { return own_; }  // as last read
  // Every one GStreamer has, as last read.
  const std::vector<model::FactoryEntry>& factories() const {
    return factories_;
  }
  // Read again. ready: GStreamer can be asked; the templates are there anyway.
  void Read(bool ready);

  void Ask(const Menus& menus);  // a command, an element, a theme
  void AskElement();
  // What can take what a src pad gives; it is put behind it.
  void AskAfter(const std::string& box, const std::string& pad);

 private:
  void Stocked(const std::vector<model::FactoryEntry>& factories,
               const std::vector<std::string>& templates);
  void AddElements(std::vector<PaletteEntry>& entries);

  doc::Library& library_;
  qtui::Background& background_;
  Window window_;
  ElementList* list_;
  CommandPalette* palette_;
  std::set<std::string> own_;  // the factories the user made
  std::vector<model::FactoryEntry> factories_;
  model::Stock stock_;
};

}  // namespace gps::ui

#endif  // GPS_UI_FINDER_FINDER_H_
