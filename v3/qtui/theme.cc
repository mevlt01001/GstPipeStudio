// theme.cc – see theme.h. The values are v2's dark ones
// (gui/base/theme/theme.cpp).
// SPDX-License-Identifier: MIT
#include "qtui/theme.h"

#include <array>
#include <cstddef>

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QPalette>

namespace gps::qtui {

const Colors& Dark() {
  static const Colors kDark{
      .background = QColor("#111413"),
      .panel = QColor("#171b1a"),
      .box = QColor("#1e2322"),
      .line = QColor("#2a302e"),
      .line_strong = QColor("#66706b"),
      .text = QColor("#e6ebe8"),
      .muted = QColor("#97a19c"),
      .disabled = QColor("#5d6762"),
      .accent = QColor("#6edc9f"),
      .accent_hover = QColor("#8ae6b3"),
      .on_accent = QColor("#0a1f13"),
      .live = QColor("#7ab8ff"),
      .error = QColor("#ff7b72"),
      .warning = QColor("#f2b54a"),
      .grid = QColor("#232927"),
      .element_header = QColor("#171b1a"),
      .template_header = QColor("#1c3428"),
      .link = QColor("#6edc9f"),
      .selection = QColor("#1c3428"),
  };
  return kDark;
}

QColor SeriesColor(int index) {
  static constexpr std::array<const char*, 6> kSeries{
      "#6edc9f", "#7ab8ff", "#38bdf8", "#a78bfa", "#f2b54a", "#34d399"};
  const int n = static_cast<int>(kSeries.size());
  return {kSeries[static_cast<std::size_t>(((index % n) + n) % n)]};
}

QFont UiFont(int point_size) {
  QFont font("DejaVu Sans", point_size);
  font.setStyleHint(QFont::SansSerif);
  return font;
}

QFont MonospaceFont(int point_size) {
  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  font.setPointSize(point_size);
  return font;
}

void Apply() {
  const Colors& c = Dark();
  QApplication::setStyle("Fusion");
  QApplication::setFont(UiFont());
  QPalette palette;
  palette.setColor(QPalette::Window, c.background);
  palette.setColor(QPalette::Base, c.panel);
  palette.setColor(QPalette::AlternateBase, QColor("#151918"));
  palette.setColor(QPalette::Button, c.box);
  for (const auto role : {QPalette::WindowText, QPalette::Text,
                          QPalette::ButtonText, QPalette::ToolTipText}) {
    palette.setColor(role, c.text);
    palette.setColor(QPalette::Disabled, role, c.disabled);
  }
  palette.setColor(QPalette::PlaceholderText, c.muted);
  palette.setColor(QPalette::ToolTipBase, c.box);
  palette.setColor(QPalette::Highlight, c.accent);
  palette.setColor(QPalette::HighlightedText, c.on_accent);
  palette.setColor(QPalette::Link, c.accent);
  palette.setColor(QPalette::LinkVisited, c.accent_hover);
  QApplication::setPalette(palette);
}

}  // namespace gps::qtui
