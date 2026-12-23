// blockpalette.h – the blocks a kind's work can use, by family, to drag out.
// Secret (C37, the palette): its families and pieces.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_UI_BLOCKSVIEW_BLOCKPALETTE_H_
#define GPS_V3_UI_BLOCKSVIEW_BLOCKPALETTE_H_

#include <string>

#include <QPixmap>
#include <QWidget>

#include "json/json.h"

class QListWidget;
class QResizeEvent;
class QScrollArea;

namespace gps::ui {

class BlockPalette : public QWidget {
  Q_OBJECT

 public:
  // A dragged entry's format: the palette's JSON object.
  static constexpr const char* kEntry = "application/x-gps-block";

  explicit BlockPalette(QWidget* parent = nullptr);
  BlockPalette(const BlockPalette&) = delete;
  BlockPalette& operator=(const BlockPalette&) = delete;
  ~BlockPalette() override;

  // forge::PaletteOf's JSON. What takes the place of another is shown once the
  // piece that is dragged or clicked is let go: it is one of those that go.
  void Show(const std::string& palette);
  void ShowFamily(const std::string& family);
  int shown() const;  // the blocks of the family

  // Around a piece's drag: what Show is told meanwhile waits.
  void Hold(bool held);

  // A block as it is dragged.
  static QPixmap PictureOf(const json::Value& block, double ratio);

 signals:
  void Taken(const std::string& entry);  // double-clicked

 protected:
  void resizeEvent(QResizeEvent* event) override;

 private:
  void Lay();
  void FitWords();  // they are read without scrolling sideways
  void Fill();

  std::string text_;
  bool held_ = false, waiting_ = false;
  json::Value palette_;
  std::string family_;
  QListWidget* families_;
  QScrollArea* pieces_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_BLOCKSVIEW_BLOCKPALETTE_H_
