// palette.h – the command palette: every command and element, found by
// typing.
// Secret (C37, the frame): how typed text picks and orders the entries, and
// how the pop-up is shown and left (Enter runs, Escape or a click away goes).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_PALETTE_PALETTE_H_
#define GPS_V3_UI_PALETTE_PALETTE_H_

#include <functional>
#include <vector>

#include <QFrame>
#include <QObject>
#include <QString>

class QKeyEvent;
class QLineEdit;
class QListWidget;
class QWidget;

namespace gps::ui {

struct PaletteEntry {
  QString text;     // "Save As", "videotestsrc"
  QString detail;   // what it is: "Command", "Element · Video test source"
  QString keys;     // "Ctrl+Shift+S"; "": none
  QString why_off;  // "": it can be run; otherwise why not, shown
  std::function<void()> run;
};

// Whether typed text picks an entry's text, and how well: 0 no; higher is
// better (the whole text, its start, a word's start, inside, its letters in
// order). Case does not matter.
int Match(const QString& typed, const QString& text);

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
  int shown() const;  // how many the search leaves
  QLineEdit& SearchField() const { return *search_; }

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void Filter();
  void Run(int row);

  QLineEdit* search_;
  QListWidget* list_;
  std::vector<PaletteEntry> entries_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_PALETTE_PALETTE_H_
