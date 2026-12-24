// theme.cc – see theme.h. A neutral graphite or paper, GStreamer's blue for
// designing, NVIDIA's green for running, GStreamer's red for errors.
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

#include "qtui/style.h"

namespace gps::qtui {
namespace {

const Colors& DarkColors() {
  static const Colors kDark{
      .background = QColor("#111214"),
      .panel = QColor("#17191c"),
      .raised = QColor("#1f2226"),
      .box = QColor("#1f2226"),
      .line = QColor("#2a2e33"),
      .outline = QColor("#3a3f46"),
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
      .warning_soft = QColor("#33290f"),
      .grid = QColor("#24272c"),
      .element_header = QColor("#17191c"),
      .template_header = QColor("#25264a"),
      .link = QColor("#6b717a"),
      .selection = QColor("#25264a"),
      .nvidia = QColor("#76b900"),
      .sink = QColor("#4fc3c7"),
      .codec = QColor("#d79bff"),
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
      .outline = QColor("#c4c9d1"),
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
      .warning_soft = QColor("#fbf0d4"),
      .grid = QColor("#d9dce2"),
      .element_header = QColor("#ffffff"),
      .template_header = QColor("#e3e3fa"),
      .link = QColor("#868b94"),
      .selection = QColor("#e3e3fa"),
      .nvidia = QColor("#76b900"),
      .sink = QColor("#0e7a80"),
      .codec = QColor("#8c2fb8"),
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
QToolTip { background: @raised; color: @text; border: 1px solid @outline;
  padding: 4px 6px; }

QMenu { background: @raised; border: 1px solid @outline; padding: 5px;
  etch-disabled-text: 0; }
QMenu::item { padding: 6px 28px 6px 26px; border-radius: 6px; color: @text; }
QMenu::item:selected { background: @accent_soft; }
QMenu::item:disabled { color: @disabled; background: transparent; }
QMenu::separator { height: 1px; background: @line; margin: 5px 8px; }
QMenu::right-arrow { margin-right: 8px; }

QWidget#TopBar { background: @panel; border-bottom: 1px solid @line; }
QWidget#TopBar QMenuBar { background: transparent; border: 0; }
QWidget#TopBar QMenuBar::item { padding: 5px 8px; border-radius: 6px;
  background: transparent; color: @text; }
QWidget#TopBar QMenuBar::item:selected { background: @box; }
QToolButton#BarIcon { border: 0; border-radius: 8px; min-width: 30px;
  min-height: 30px; }
QToolButton#BarIcon:hover { background: @box; }
QToolButton#Word { border: 0; border-radius: 6px; padding: 4px 6px;
  color: @muted; }
QToolButton#Word[tone="live"] { color: @live; }
QToolButton#Word[tone="warning"] { color: @warning; }
QToolButton#Word[tone="error"] { color: @error; }
QToolButton#WindowButton, QToolButton#WindowClose { border: 0;
  border-radius: 6px; min-width: 32px; min-height: 30px; }
QToolButton#WindowButton:hover { background: @box; }
QToolButton#WindowClose:hover { background: @error; }

QPushButton, QToolButton#Check, QToolButton#Stop, QToolButton#BarButton {
  border: 1px solid @outline; border-radius: 8px; background: @panel;
  color: @text; font-weight: 600; min-height: 28px; padding: 0 14px; }
QPushButton:hover, QToolButton#Check:hover, QToolButton#BarButton:hover {
  background: @box; }
QPushButton:focus { border-color: @accent; }
QPushButton:disabled, QToolButton#Check:disabled, QToolButton#Stop:disabled,
QToolButton#BarButton:disabled { color: @disabled; border-color: @line; }
QToolButton#Stop { color: @error; border-color: @error; }
QToolButton#Stop:hover { background: @box; }
QToolButton#Run { background: @run; color: @on_run; border: 1px solid @run;
  border-radius: 8px; font-weight: 600; min-height: 28px; padding: 0 14px; }
QToolButton#Run:hover { background: @run_hover; }
QToolButton#Run:disabled { background: @box; border-color: @box;
  color: @disabled; }
QPushButton:default, QToolButton#Primary { background: @accent;
  color: @on_accent; border: 1px solid @accent; border-radius: 8px;
  font-weight: 600; min-height: 28px; padding: 0 14px; }
QPushButton:default:hover, QToolButton#Primary:hover {
  background: @accent_hover; }
QPushButton:default:disabled, QToolButton#Primary:disabled {
  background: @box; border-color: @box; color: @disabled; }
QToolButton#LinkButton { border: 0; color: @accent; padding: 2px 4px; }
QToolButton#LinkButton:hover { text-decoration: underline; }
QToolButton#LockedPart { border: 0; color: @muted; padding: 2px 4px; }

QWidget#Rail { background: @panel; border-right: 1px solid @line; }
QToolButton#RailButton { border: 0; border-radius: 8px; min-width: 36px;
  min-height: 34px; }
QToolButton#RailButton:hover { background: @box; }
QToolButton#RailButton:checked { background: @accent_soft; }
QWidget#Side { background: @panel; }
QFrame#Inspector { background: @panel; border: 1px solid @outline;
  border-radius: 12px; }
QWidget#Side QAbstractScrollArea, QWidget#Inspector QAbstractScrollArea,
QWidget#Inspector QScrollArea > QWidget > QWidget {
  background: transparent; }
QLabel#SideTitle { font-weight: 600; }
QLabel#InspectorTitle { font-weight: 700; }
QLabel#SetAs { color: @accent; font-size: @wordspt; }
QFrame#Line { background: @line; border: 0; }
QLabel#PaneTitle { color: @muted; font-size: @smallpt; font-weight: 600; }
QLabel#ProjectName { font-weight: 600; }
QLabel#Hint, QLabel#PartWhat, QLabel#Muted { color: @muted;
  font-size: @wordspt; }

QLineEdit, QPlainTextEdit#Field, QTextEdit#Field {
  background: @background; border: 1px solid @outline; border-radius: 7px;
  color: @text; selection-background-color: @accent;
  selection-color: @on_accent; }
QLineEdit { padding: 0 9px; min-height: 26px; }
QLineEdit:hover { border-color: @line_strong; }
QLineEdit:focus, QLineEdit[changed="true"] { border-color: @accent; }
QLineEdit:disabled { color: @disabled; border-color: @line; }
QLineEdit[bare="true"] { background: transparent; border: 0; padding: 0;
  min-height: 0; }
QComboBox QAbstractItemView { background: @raised; border: 1px solid @outline;
  selection-background-color: @accent_soft; selection-color: @text;
  outline: 0; }
QCheckBox { spacing: 8px; }
QToolButton#FieldButton, QToolButton[class="FieldButton"] { border: 0;
  border-radius: 5px; padding: 3px; }
QToolButton#FieldButton:hover, QToolButton[class="FieldButton"]:hover {
  background: @box; }
QToolButton#FieldButton:checked { background: @accent_soft; }
QToolButton[class="Reset"] { border: 0; padding: 0 1px; color: @muted;
  font-size: @wordspt; }
QToolButton[class="Reset"]:hover { color: @text;
  text-decoration: underline; }
QToolButton[class="Reset"]:disabled { color: @disabled; }
QToolButton#Changed { border: 0; border-radius: 5px; padding: 2px 5px;
  color: @accent; font-size: @wordspt; }
QToolButton#Changed:hover { background: @box; }
QToolButton#Changed:checked { background: @accent_soft; }

QScrollBar { background: transparent; border: 0; margin: 0; }
QScrollBar:vertical { width: 10px; }
QScrollBar:horizontal { height: 10px; }
QScrollBar::handle { background: @outline; border-radius: 3px;
  margin: 2px; }
QScrollBar::handle:vertical { min-height: 28px; }
QScrollBar::handle:horizontal { min-width: 28px; }
QScrollBar::handle:hover { background: @line_strong; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QAbstractScrollArea::corner { background: transparent; }

QListWidget { background: transparent; outline: 0; }
QListWidget::item { padding: 3px 4px; border-radius: 6px; }
QListWidget::item:hover { background: @box; }
QListWidget::item:selected { background: @accent_soft; color: @text; }
QHeaderView { background: transparent; }
QHeaderView::section { background: transparent; color: @muted; border: 0;
  border-bottom: 1px solid @line; padding: 4px 10px; }

QTabWidget::pane { border: 0; border-top: 1px solid @line; }
QTabBar::tab { background: transparent; border: 0; padding: 7px 12px;
  color: @muted; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: @text; }
QTabBar::tab:selected { color: @text; border-bottom: 2px solid @accent; }
QTabWidget#Documents { background: @panel; }
QTabBar#DocumentTabs::tab { padding: 8px 6px 8px 12px; border: 0;
  border-top: 2px solid transparent; border-right: 1px solid @line; }
QTabBar#DocumentTabs::tab:selected { background: @background;
  border-top: 2px solid @accent; }

QFrame#ZoomBar, QFrame#Find { background: @panel; border: 1px solid @line;
  border-radius: 9px; }
QFrame#Find { border-color: @outline; }
QFrame#ZoomBar QToolButton, QFrame#Find QToolButton { border: 0;
  border-radius: 6px; color: @muted; min-width: 24px; min-height: 24px;
  padding: 0 3px; }
QFrame#ZoomBar QToolButton:hover, QFrame#Find QToolButton:hover {
  background: @box; color: @text; }
QToolButton#Outside { background: @panel; border: 1px solid @line;
  border-radius: 8px; color: @muted; padding: 6px 10px; }
QToolButton#Outside:hover { border-color: @outline; color: @text; }

QWidget#Strip { background: @panel; border-top: 1px solid @line; }
QWidget#Panes { background: @panel; border-top: 1px solid @line; }
QToolButton#StripButton { border: 1px solid @outline; border-radius: 6px;
  padding: 3px 10px; color: @text; }
QToolButton#StripButton:hover { background: @box; }

QFrame#Finding { background: @warning_soft; border: 1px solid @warning;
  border-radius: 10px; }
QFrame#Problem { border: 0; border-radius: 8px; }
QFrame#Problem:hover, QFrame#Problem:focus { background: @box; }
QTableWidget { background: transparent; outline: 0;
  selection-background-color: @accent_soft; selection-color: @text; }

QFrame#Palette { background: @panel; border: 1px solid @outline;
  border-radius: 12px; }

QWidget#StudioBar { background: @panel; border-bottom: 1px solid @line; }
QToolButton#ViewButton { border: 0; border-radius: 7px; padding: 6px 14px;
  color: @muted; }
QToolButton#ViewButton:hover { background: @box; color: @text; }
QToolButton#ViewButton:checked { background: @accent_soft; color: @text; }
QLabel#Banner { background: @warning_soft; color: @text; padding: 8px 14px; }
QFrame#Notice { background: @warning_soft; border-bottom: 1px solid @line; }
QLabel#FormError { color: @error; }
QFrame#Part, QFrame#PropertyCard { border: 1px solid @line;
  border-radius: 10px; background: @panel; }
QFrame#Part[hole="true"] { border-left: 3px solid @accent; }
QLabel#PieceWords, QLabel#FamilyAbout { font-size: @wordspt; }
QLabel#PieceWords { color: @muted; }
)");
  const std::array<std::pair<const char*, QColor>, 22> roles{{
      {"@panel", c.panel},
      {"@raised", c.raised},
      {"@background", c.background},
      {"@box", c.box},
      {"@line_strong", c.line_strong},  // before @line: it starts so
      {"@line", c.line},
      {"@outline", c.outline},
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
      {"@live", c.live},
      {"@error", c.error},
      {"@warning_soft", c.warning_soft},  // before @warning
      {"@warning", c.warning},
      {"@nvidia", c.nvidia},
  }};
  for (const auto& [role, color] : roles) {
    sheet.replace(role, color.name());
  }
  sheet.replace("@words", QString::number(kWordsSize));
  sheet.replace("@small", QString::number(kSmallSize));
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

QFont UiFont(double points) {
  QFont font;
  font.setFamilies({"Ubuntu", "Ubuntu Sans", "DejaVu Sans"});
  font.setStyleHint(QFont::SansSerif);
  font.setPointSizeF(points);
  return font;
}

QFont MonospaceFont(double points) {
  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  font.setPointSizeF(points);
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
    QApplication::setStyle(new Style);  // the application's
    QApplication::setFont(UiFont());
    return true;
  }();
  (void)kFollowing;
  Now().chosen = scheme;
  Put(ColorsOf(scheme));
}

}  // namespace gps::qtui
