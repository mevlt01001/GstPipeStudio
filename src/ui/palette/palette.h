// palette.h – what one types to find a command or an element, and run it.
// Secret: how the best of many is found and shown while one types (search's
// rules), and which keys choose. What the entries are is the caller's.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_PALETTE_PALETTE_H_
#define GPS_UI_PALETTE_PALETTE_H_

#include <functional>
#include <vector>

#include <QFrame>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "model/stock/stock.h"
#include "qtui/icons.h"

class QEvent;
class QLineEdit;
class QListWidget;

namespace gps::qtui {
class SearchField;
}  // namespace gps::qtui

namespace gps::ui {

struct PaletteEntry {
  QString text;          // "Save As", "videotestsrc"
  QString words;         // what it does; found by them too
  QString keys = {};     // "Ctrl+Shift+S"
  QString why_off = {};  // "": it can be run; otherwise shown, for words
  std::function<void()> run = {};
  qtui::Icon icon = qtui::Icon::kRight;
  qtui::Ink ink = qtui::Ink::kMuted;
  QString typed = {};    // found by these too, not shown
  bool everyday = true;  // before the others
  bool nvidia = false;
};
PaletteEntry EntryOf(const model::StockItem& item, std::function<void()> run,
                     const QString& why_off = {});

class CommandPalette : public QFrame {
  Q_OBJECT

 public:
  explicit CommandPalette(QWidget* parent);  // shown over it
  CommandPalette(const CommandPalette&) = delete;
  CommandPalette& operator=(const CommandPalette&) = delete;
  ~CommandPalette() override;

  // Shows them, the search empty and in focus; Enter runs the chosen one if
  // it can be run, and the palette goes.
  // asks: the empty search's words, what is chosen here.
  void Open(std::vector<PaletteEntry> entries,
            const QString& asks = "Type a command or an element");
  int shown() const { return found_; }  // how many the search leaves
  QLineEdit& SearchField() const;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void Filter();
  void Step(int by);  // to the next one that can run
  void Leave();       // hidden; the keyboard is where it was before
  void Run(int row);

  qtui::SearchField* search_;
  QListWidget* list_;
  std::vector<PaletteEntry> entries_;
  int found_ = 0;
  QPointer<QWidget> before_;  // had the keyboard when it came
};

}  // namespace gps::ui

#endif  // GPS_UI_PALETTE_PALETTE_H_
