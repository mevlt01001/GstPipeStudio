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

  void Show(const std::string& palette);  // forge::PaletteOf's JSON
  void ShowFamily(const std::string& family);
  int shown() const;  // the blocks of the family

  // A block as it is dragged.
  static QPixmap PictureOf(const json::Value& block, double ratio);

 signals:
  void Taken(const std::string& entry);  // double-clicked

 private:
  void Fill();

  std::string text_;
  json::Value palette_;
  std::string family_;
  QListWidget* families_;
  QScrollArea* pieces_;
};

}  // namespace gps::ui

#endif  // GPS_V3_UI_BLOCKSVIEW_BLOCKPALETTE_H_
