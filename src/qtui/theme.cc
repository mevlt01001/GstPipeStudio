// theme.cc – see theme.h. The values are the "combined" direction of the
// design (docs/v3/step9-ui.md §2): a neutral graphite or paper, GStreamer's
// blue for designing, NVIDIA's green for running, GStreamer's red for errors.
// SPDX-License-Identifier: MIT
#include "qtui/theme.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QObject>
#include <QPalette>
#include <QString>
#include <QStyleHints>
#include <Qt>

namespace gps::qtui {
namespace {

const Colors& DarkColors() {
  static const Colors kDark{
      .background = QColor("#111214"),
      .panel = QColor("#17191c"),
      .raised = QColor("#1f2226"),
      .box = QColor("#1f2226"),
      .line = QColor("#2a2e33"),
      .line_strong = QColor("#6b717a"),
      .text = QColor("#e7e9ec"),
      .muted = QColor("#9aa0a8"),
      .disabled = QColor("#5d636b"),
      .accent = QColor("#8c8cff"),
      .accent_hover = QColor("#a5a5ff"),
      .accent_soft = QColor("#25264a"),
      .on_accent = QColor("#0c0c2e"),
      .run = QColor("#76b900"),
      .on_run = QColor("#0b1400"),
      .live = QColor("#8fd400"),
      .error = QColor("#ff6b6b"),
      .warning = QColor("#f2b54a"),
      .grid = QColor("#24272c"),
      .element_header = QColor("#17191c"),
      .template_header = QColor("#25264a"),
      .link = QColor("#6b717a"),
      .selection = QColor("#25264a"),
      .nvidia = QColor("#76b900"),
      .code_keyword = QColor("#c4a5ff"),
      .code_text = QColor("#9fd49a"),
      .code_number = QColor("#f2b54a"),
      .code_name = QColor("#ec9bf5"),
      .note = QColor("#2b2718"),
      .note_ink = QColor("#e6cf8a"),
  };
  return kDark;
}

const Colors& LightColors() {
  static const Colors kLight{
      .background = QColor("#f4f5f7"),
      .panel = QColor("#ffffff"),
      .raised = QColor("#ffffff"),
      .box = QColor("#eceef2"),
      .line = QColor("#dee1e6"),
      .line_strong = QColor("#868b94"),
      .text = QColor("#181a1f"),
      .muted = QColor("#575c66"),
      .disabled = QColor("#9ea3ab"),
      .accent = QColor("#3232cc"),
      .accent_hover = QColor("#2828a8"),
      .accent_soft = QColor("#e3e3fa"),
      .on_accent = QColor("#ffffff"),
      .run = QColor("#76b900"),
      .on_run = QColor("#0b1400"),
      .live = QColor("#4f7d00"),
      .error = QColor("#c81e1e"),
      .warning = QColor("#8a5a00"),
      .grid = QColor("#d9dce2"),
      .element_header = QColor("#ffffff"),
      .template_header = QColor("#e3e3fa"),
      .link = QColor("#868b94"),
      .selection = QColor("#e3e3fa"),
      .nvidia = QColor("#76b900"),
      .code_keyword = QColor("#6a35c9"),
      .code_text = QColor("#2a6e2f"),
      .code_number = QColor("#8a5a00"),
      .code_name = QColor("#8c2f9b"),
      .note = QColor("#fbf5dd"),
      .note_ink = QColor("#6b5608"),
  };
  return kLight;
}

bool SystemIsDark() {
  // Unknown (no desktop says): dark, the studio's first look.
  return QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
}

struct State {
  Scheme chosen = Scheme::kSystem;  // what Apply was last given
  const Colors* current = nullptr;
};

State& Now() {
  static State state;
  return state;
}

// The frame's named parts (objectName) and the flat look of lists, tabs and
// fields. @role is the scheme's colour.
QString Sheet(const Colors& c) {
  QString sheet(R"(
QAbstractScrollArea { border: 0; }
QWidget#TopBar { background: @panel; border-bottom: 1px solid @line; }
QMenu { background: @panel; border: 1px solid @line; padding: 4px;
  etch-disabled-text: 0; }
QMenu::item { padding: 5px 24px; border-radius: 4px; color: @text; }
QMenu::item:selected { background: @accent_soft; }
QMenu::item:disabled { color: @disabled; }
QMenu::separator { height: 1px; background: @line; margin: 4px 8px; }
QWidget#TopBar QMenuBar { background: transparent; }
QWidget#TopBar QMenuBar::item { padding: 4px 8px; border-radius: 6px; }
QWidget#TopBar QMenuBar::item:selected { background: @raised; }
QWidget#Rail { background: @panel; border-right: 1px solid @line; }
QToolButton#RailButton { border: 0; border-radius: 6px; color: @muted;
  font-size: 18px; min-width: 34px; min-height: 34px; }
QToolButton#RailButton:hover { background: @raised; }
QToolButton#RailButton:checked { background: @accent_soft; color: @text; }
QWidget#Side, QWidget#Inspector { background: @panel; }
QWidget#Side QAbstractScrollArea, QWidget#Inspector QAbstractScrollArea,
QWidget#Inspector QScrollArea > QWidget > QWidget {
  background: transparent; }
QLabel#PaneTitle { color: @muted; font-size: 8pt; font-weight: 600;
  letter-spacing: 1px; }
QLineEdit { background: @raised; border: 1px solid @line; border-radius: 6px;
  padding: 4px 8px; selection-background-color: @accent; }
QLineEdit:focus { border-color: @accent; }
QComboBox { background: @raised; border: 1px solid @line; border-radius: 6px;
  padding: 4px 8px; }
QComboBox:focus { border-color: @accent; }
QCheckBox::indicator:unchecked, QRadioButton::indicator:unchecked {
  background: @raised; border: 1px solid @muted; width: 12px; height: 12px;
  border-radius: 3px; }
QRadioButton::indicator:unchecked { border-radius: 7px; }
QRadioButton::indicator:checked { background: @on_accent; width: 6px;
  height: 6px; border: 4px solid @accent; border-radius: 7px; }
QScrollBar { background: transparent; border: 0; margin: 0; }
QScrollBar:vertical { width: 11px; }
QScrollBar:horizontal { height: 11px; }
QScrollBar::handle { background: @line_strong; border-radius: 3px;
  margin: 2px 3px; }
QScrollBar::handle:vertical { min-height: 28px; }
QScrollBar::handle:horizontal { min-width: 28px; margin: 3px 2px; }
QScrollBar::handle:hover { background: @muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QAbstractScrollArea::corner { background: transparent; }
QListWidget::item { padding: 3px 4px; border-radius: 4px; }
QListWidget::item:hover { background: @raised; }
QListWidget::item:selected { background: @accent_soft; color: @text; }
QTabBar::tab { background: transparent; border: 0; padding: 7px 12px;
  color: @muted; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: @text; }
QTabBar::tab:selected { color: @text; border-bottom: 2px solid @accent; }
QTabWidget::pane { border: 0; border-top: 1px solid @line; }
QTabWidget#Documents::pane { border: 0; }
QToolButton#TabClose { border: 0; border-radius: 4px; color: @muted;
  padding: 0 4px; }
QToolButton#TabClose:hover { background: @raised; color: @text; }
QToolButton#HistoryButton { border: 0; border-radius: 6px; color: @text;
  font-size: 16px; min-width: 28px; min-height: 28px; }
QToolButton#HistoryButton:hover { background: @raised; }
QToolButton#HistoryButton:disabled { color: @disabled; }
QToolButton#NewTab { border: 0; color: @muted;
  font-size: 16px; min-width: 40px; min-height: 32px;
  background: @background; }
QToolButton#NewTab:hover { background: @raised; color: @text; }
QHeaderView::section { background: @panel; color: @muted; border: 0;
  border-bottom: 1px solid @line; padding: 4px 8px; }
QToolButton#Validate, QToolButton#Stop { border: 1px solid @line_strong;
  border-radius: 6px; padding: 5px 12px; color: @text; }
QToolButton#Stop { color: @error; }
QToolButton#Validate:hover, QToolButton#Stop:hover { background: @raised; }
QToolButton#Run { background: @run; color: @on_run; border: 0;
  border-radius: 6px; padding: 6px 16px; font-weight: 600; }
QToolButton#Run:hover { background: @run_hover; }
QToolButton#Validate:disabled, QToolButton#Stop:disabled {
  color: @disabled; border-color: @line; }
QToolButton#Run:disabled { background: @box; color: @disabled; }
QToolButton#Search { background: @raised; border: 1px solid @line;
  border-radius: 6px; padding: 5px 12px; color: @muted; text-align: left; }
QToolButton#WindowButton, QToolButton#WindowClose { border: 0;
  border-radius: 6px; color: @muted; min-width: 32px; min-height: 28px;
  font-size: 13px; }
QToolButton#WindowButton:hover { background: @raised; color: @text; }
QToolButton#WindowClose:hover { background: #e81123; color: #ffffff; }
QToolButton#MetricChip, QToolButton#ElementChip { border: 1px solid @line;
  border-radius: 11px; padding: 2px 10px; color: @muted;
  background: transparent; }
QToolButton#MetricChip:hover, QToolButton#ElementChip:hover {
  border-color: @line_strong; color: @text; }
QToolButton#MetricChip:checked { background: @accent_soft;
  border-color: @accent; color: @text; }
QToolButton#ElementChip:checked { background: @raised; color: @text; }
QToolButton#FilterToggle { border: 1px solid @line; border-radius: 6px;
  padding: 4px 8px; color: @muted; }
QToolButton#FilterToggle:hover, QToolButton#FilterToggle:checked {
  color: @text; border-color: @line_strong; }
QToolButton#FilterToggle[active="true"] { color: @accent; border-color: @accent; }
QToolButton#FilterClear { border: 0; color: @accent; padding: 2px 0; }
QToolButton#FilterClear:hover { text-decoration: underline; }
QToolButton#Search:hover { border-color: @line_strong; }
QFrame#Palette { background: @raised; border: 1px solid @line_strong;
  border-radius: 10px; }
QFrame#Palette QListWidget::item { padding: 4px 8px; border-radius: 6px; }
QFrame#Palette QListWidget::item:selected { background: @accent_soft;
  color: @text; }
QFrame#Palette QListWidget::item:disabled { color: @disabled; }
QWidget#ZoomBar { background: @raised; border: 1px solid @line;
  border-radius: 8px; }
QWidget#ZoomBar QToolButton { border: 0; border-radius: 6px; color: @text;
  min-width: 24px; min-height: 24px; font-size: 13px; }
QWidget#ZoomBar QToolButton:hover { background: @accent_soft; }
QWidget#ZoomBar QLabel { color: @muted; }
QWidget#StudioBar { background: @panel; border-bottom: 1px solid @line; }
QToolButton#ViewButton { border: 0; border-radius: 6px; padding: 5px 14px;
  color: @muted; }
QToolButton#ViewButton:hover { background: @raised; color: @text; }
QToolButton#ViewButton:checked { background: @accent_soft; color: @text; }
QToolButton#BarButton { border: 1px solid @line_strong; border-radius: 6px;
  padding: 5px 12px; color: @text; }
QToolButton#BarButton:hover { background: @raised; }
QToolButton#BarButton:disabled { color: @disabled; border-color: @line; }
QToolButton#Primary { background: @accent; color: @on_accent; border: 0;
  border-radius: 6px; padding: 6px 14px; font-weight: 600; }
QToolButton#Primary:hover { background: @accent_hover; }
QToolButton#Primary:disabled { background: @box; color: @disabled; }
QToolButton#LinkButton { border: 0; color: @accent; padding: 2px 4px; }
QToolButton#LockedPart { border: 0; color: @muted; padding: 2px 4px; }
QToolButton#LinkButton:hover { text-decoration: underline; }
QLabel#Hint, QLabel#PartWhat, QLabel#Muted { color: @muted; }
QLabel#ProjectName { font-weight: 600; font-size: 11pt; }
QLabel#Banner { background: @box; color: @warning; padding: 6px 12px; }
QFrame#Notice { background: @box; border-bottom: 1px solid @line; }
QFrame#Notice QLabel { color: @warning; }
QLabel#FormError { color: @error; }
QFrame#Part, QFrame#PropertyCard { border: 1px solid @line;
  border-radius: 8px; background: @panel; }
QFrame#Part[hole="true"] { border-left: 3px solid @accent; }
QLabel#PieceWords { color: @muted; font-size: 9pt; }
QLabel#FamilyAbout { color: @text; font-size: 9pt; }
QStatusBar { background: @panel; border-top: 1px solid @line; color: @muted; }
)");
  const std::array<std::pair<const char*, QColor>, 17> roles{{
      {"@panel", c.panel},
      {"@raised", c.raised},
      {"@box", c.box},
      {"@line_strong", c.line_strong},  // before @line: it starts so
      {"@line", c.line},
      {"@text", c.text},
      {"@muted", c.muted},
      {"@disabled", c.disabled},
      {"@accent_soft", c.accent_soft},  // before @accent
      {"@accent_hover", c.accent_hover},
      {"@accent", c.accent},
      {"@run_hover", c.run.lighter(112)},  // before @run
      {"@run", c.run},
      {"@on_run", c.on_run},
      {"@on_accent", c.on_accent},
      {"@error", c.error},
      {"@warning", c.warning},
  }};
  for (const auto& [role, color] : roles) {
    sheet.replace(role, color.name());
  }
  return sheet;
}

void Put(const Colors& c) {
  Now().current = &c;
  QPalette palette;
  palette.setColor(QPalette::Window, c.background);
  palette.setColor(QPalette::Base, c.panel);
  palette.setColor(QPalette::AlternateBase, c.raised);
  palette.setColor(QPalette::Button, c.raised);
  for (const auto role : {QPalette::WindowText, QPalette::Text,
                          QPalette::ButtonText, QPalette::ToolTipText}) {
    palette.setColor(role, c.text);
    palette.setColor(QPalette::Disabled, role, c.disabled);
  }
  palette.setColor(QPalette::PlaceholderText, c.muted);
  palette.setColor(QPalette::ToolTipBase, c.raised);
  palette.setColor(QPalette::Mid, c.line);
  palette.setColor(QPalette::Dark, c.line_strong);
  palette.setColor(QPalette::Highlight, c.accent);
  palette.setColor(QPalette::HighlightedText, c.on_accent);
  palette.setColor(QPalette::Link, c.accent);
  palette.setColor(QPalette::LinkVisited, c.accent_hover);
  QApplication::setPalette(palette);
  qApp->setStyleSheet(Sheet(c));
}

}  // namespace

const Colors& ColorsOf(Scheme scheme) {
  switch (scheme) {
    case Scheme::kDark:
      return DarkColors();
    case Scheme::kLight:
      return LightColors();
    case Scheme::kSystem:
      break;
  }
  return SystemIsDark() ? DarkColors() : LightColors();
}

const Colors& Current() {
  return Now().current ? *Now().current : DarkColors();
}

bool IsDark() { return &Current() == &DarkColors(); }

std::string_view NameOf(Scheme scheme) {
  switch (scheme) {
    case Scheme::kDark:
      return "dark";
    case Scheme::kLight:
      return "light";
    case Scheme::kSystem:
      break;
  }
  return "system";
}

std::optional<Scheme> SchemeNamed(std::string_view name) {
  for (const Scheme s : {Scheme::kSystem, Scheme::kDark, Scheme::kLight}) {
    if (NameOf(s) == name) return s;
  }
  return std::nullopt;
}

QColor FamilyColor(std::string_view family) {
  struct Family {
    std::string_view name;
    const char* color;
  };
  static constexpr std::array<Family, 15> kFamilies{{
      {"Events", "#8a6100"},
      {"Frame", "#4653d9"},
      {"Audio", "#4653d9"},
      {"Buffer", "#4653d9"},
      {"Objects", "#1c6fa8"},
      {"Places", "#2c62b8"},
      {"Properties", "#963ca4"},
      {"Variables", "#b4461a"},
      {"Lists", "#a3472f"},
      {"Functions", "#8f3b52"},
      {"Control", "#0f7672"},
      {"Math", "#2f7a3a"},
      {"Output", "#b03a68"},
      {"C++", "#566070"},
      {"Notes", "#7a6a2c"},
  }};
  for (const Family& f : kFamilies) {
    if (f.name == family) return {f.color};
  }
  return {"#566070"};
}

QColor SeriesColor(int index) {
  // Read on both: GStreamer's blue, NVIDIA's green, then four more.
  static constexpr std::array<const char*, 6> kSeries{
      "#6f6ff2", "#76b900", "#0ea5c6", "#c06ad8", "#e0a030", "#e05a5a"};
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

bool IsSchemeChange(const QEvent& event) {
  return event.type() == QEvent::PaletteChange ||
         event.type() == QEvent::ApplicationPaletteChange;
}

void Apply(Scheme scheme) {
  static const bool kFollowing = [] {  // once: the desktop's changes
    QObject::connect(QGuiApplication::styleHints(),
                     &QStyleHints::colorSchemeChanged, qApp, [] {
                       if (Now().chosen == Scheme::kSystem) {
                         Put(ColorsOf(Scheme::kSystem));
                       }
                     });
    QApplication::setStyle("Fusion");
    QApplication::setFont(UiFont());
    return true;
  }();
  (void)kFollowing;
  Now().chosen = scheme;
  Put(ColorsOf(scheme));
}

}  // namespace gps::qtui
