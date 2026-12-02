// theme.cpp – Emerald dual-theme palettes (Dark & Light) used by the global stylesheet and canvas painters.
#include "theme.h"
#include "wheelguard.h"

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPolygonF>
#include <QTemporaryDir>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr auto localStyleProperty = "gpsThemeStyle";

struct Colour {
    const char* token;
    const char* dark;
    const char* light;
    QColor value(Theme::Mode mode) const { return QColor(mode == Theme::Mode::Light ? light : dark); }
};

constexpr Colour bgColour{"@bg@", "#111413", "#f4f6f5"};
constexpr Colour panelColour{"@panel@", "#171b1a", "#ffffff"};
constexpr Colour boxColour{"@box@", "#1e2322", "#ffffff"};
constexpr Colour lineColour{"@line@", "#2a302e", "#dce2df"};
constexpr Colour lineStrongColour{"@lineStrong@", "#66706b", "#87928c"};
constexpr Colour textColour{"@text@", "#e6ebe8", "#18201c"};
constexpr Colour mutedColour{"@muted@", "#97a19c", "#56625c"};
constexpr Colour accentColour{"@accent@", "#6edc9f", "#1f7a4d"};
constexpr Colour hoverColour{"@hover@", "#8ae6b3", "#17633e"};
constexpr Colour onAccentColour{"@onAccent@", "#0a1f13", "#ffffff"};
constexpr Colour accentSoftColour{"@accentSoft@", "#1c3428", "#ddf0e5"};
constexpr Colour liveColour{"@live@", "#7ab8ff", "#1f5fad"};
constexpr Colour errorColour{"@error@", "#ff7b72", "#b42318"};
constexpr Colour warningColour{"@warning@", "#f2b54a", "#8a5a00"};
constexpr Colour gridColour{"@grid@", "#232927", "#dfe5e2"};
constexpr Colour elementHeaderColour{"@elementHeader@", "#171b1a", "#f4f6f5"};
constexpr Colour templateHeaderColour{"@templateHeader@", "#1c3428", "#ddf0e5"};
constexpr Colour linkColour{"@link@", "#6edc9f", "#1f7a4d"};
constexpr Colour selectionColour{"@selection@", "#1c3428", "#ddf0e5"};
constexpr Colour itemHoverColour{"@itemHover@", "#252b29", "#edf1ef"};
constexpr Colour disabledColour{"@disabled@", "#5d6762", "#9aa49f"};
constexpr Colour disabledAccentColour{"@disabledAccent@", "#1c3428", "#cfe3d7"};
constexpr Colour disabledOnAccentColour{"@disabledOnAccent@", "#698a77", "#5c7567"};
constexpr Colour buttonColour{"@button@", "#1e2322", "#ffffff"};
constexpr Colour disabledBorderColour{"@disabledBorder@", "#232927", "#e3e8e5"};
constexpr Colour indicatorBorderColour{"@indicatorBorder@", "#66706b", "#87928c"};
constexpr Colour alternateColour{"@alternate@", "#151918", "#f7f9f8"};
constexpr Colour chromeColour{"@chrome@", "#171b1a", "#ffffff"};
constexpr Colour scrollbarColour{"@scrollbar@", "#3a423f", "#c4ccc8"};
constexpr Colour chipColour{"@chip@", "#1e2322", "#edf1ef"};
constexpr Colour chipMutedColour{"@chipMuted@", "#97a19c", "#56625c"};
constexpr Colour dangerColour{"@danger@", "#3a1d1b", "#fbe7e5"};
constexpr Colour dangerTextColour{"@dangerText@", "#ff7b72", "#b42318"};

QString resolve(QString css, Theme::Mode mode) {
    static constexpr Colour colours[] = {
        bgColour, panelColour, boxColour, lineColour, lineStrongColour, textColour,
        mutedColour, accentColour, hoverColour, onAccentColour, accentSoftColour,
        liveColour, errorColour, warningColour, gridColour, elementHeaderColour,
        templateHeaderColour, linkColour, selectionColour, itemHoverColour,
        disabledColour, disabledAccentColour, disabledOnAccentColour, buttonColour,
        disabledBorderColour, indicatorBorderColour, alternateColour, chromeColour,
        scrollbarColour, chipColour, chipMutedColour, dangerColour, dangerTextColour,
    };
    for (const auto& colour : colours) {
        if (css.contains(colour.token)) css.replace(colour.token, colour.value(mode).name());
    }
    return css.replace("@focus@", accentColour.value(mode).name());
}

QTemporaryDir& assetDir() {
    static QTemporaryDir dir;
    return dir;
}

// Qt style sheets cannot draw crisp HiDPI triangles or checkmarks natively once indicator styles are overridden.
QString arrowFile(bool up, const QColor& colour) {
    const QString path = assetDir().filePath(QString("arrow-%1-%2.png").arg(up ? "up" : "down", colour.name().mid(1)));
    if (!QFile::exists(path)) {
        QImage image(20, 12, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(2.0);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(colour);
        p.drawPolygon(up ? QPolygonF({{1.0, 5.2}, {9.0, 5.2}, {5.0, 1.0}})
                         : QPolygonF({{1.0, 1.0}, {9.0, 1.0}, {5.0, 5.2}}));
        p.end();
        image.save(path);
    }
    return path;
}

QString checkFile(const QColor& colour) {
    const QString path = assetDir().filePath(QString("check-%1.png").arg(colour.name().mid(1)));
    if (!QFile::exists(path)) {
        QImage image(28, 28, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(2.0);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(colour, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF({{3.0, 7.2}, {5.8, 10.2}, {11.0, 4.0}}));
        p.end();
        image.save(path);
    }
    return path;
}

QString radioFile(const QColor& colour) {
    const QString path = assetDir().filePath(QString("radio-%1.png").arg(colour.name().mid(1)));
    if (!QFile::exists(path)) {
        QImage image(28, 28, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(2.0);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(colour);
        p.drawEllipse(QPointF(7.0, 7.0), 3.4, 3.4);
        p.end();
        image.save(path);
    }
    return path;
}

double luminance(const QColor& c) {
    auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

}  // namespace

Theme& Theme::instance() {
    static Theme theme;
    return theme;
}

Theme::Mode Theme::mode() { return instance().mode_; }

QColor Theme::background() { return bgColour.value(mode()); }
QColor Theme::surface() { return panelColour.value(mode()); }
QColor Theme::panel() { return panelColour.value(mode()); }
QColor Theme::raised() { return boxColour.value(mode()); }
QColor Theme::box() { return boxColour.value(mode()); }
QColor Theme::line() { return lineColour.value(mode()); }
QColor Theme::lineStrong() { return lineStrongColour.value(mode()); }
QColor Theme::text() { return textColour.value(mode()); }
QColor Theme::muted() { return mutedColour.value(mode()); }
QColor Theme::accent() { return accentColour.value(mode()); }
QColor Theme::accentHover() { return hoverColour.value(mode()); }
QColor Theme::onAccent() { return onAccentColour.value(mode()); }
QColor Theme::accentSoft() { return accentSoftColour.value(mode()); }
QColor Theme::live() { return liveColour.value(mode()); }
QColor Theme::error() { return errorColour.value(mode()); }
QColor Theme::errorSoft() { return dangerColour.value(mode()); }
QColor Theme::warning() { return warningColour.value(mode()); }
QColor Theme::grid() { return gridColour.value(mode()); }
QColor Theme::elementHeader() { return elementHeaderColour.value(mode()); }
QColor Theme::templateHeader() { return templateHeaderColour.value(mode()); }
QColor Theme::link() { return linkColour.value(mode()); }
QColor Theme::selection() { return selectionColour.value(mode()); }
QColor Theme::itemHover() { return itemHoverColour.value(mode()); }
QColor Theme::chrome() { return chromeColour.value(mode()); }
QColor Theme::button() { return buttonColour.value(mode()); }

QColor Theme::chartSeries(int series) {
    static constexpr const char* kDarkSeries[] = {"#6edc9f", "#7ab8ff", "#38bdf8", "#a78bfa", "#f2b54a", "#34d399"};
    static constexpr const char* kLightSeries[] = {"#1f7a4d", "#1f5fad", "#0284c7", "#6d28d9", "#8a5a00", "#0f766e"};
    const int idx = ((series % 6) + 6) % 6;
    return QColor(mode() == Mode::Light ? kLightSeries[idx] : kDarkSeries[idx]);
}

QFont Theme::uiFont(int pointSize) {
    QFont font("DejaVu Sans", pointSize);
    font.setStyleHint(QFont::SansSerif);
    return font;
}

QFont Theme::monospaceFont(int pointSize) {
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(pointSize);
    return font;
}

void Theme::onChanged(QObject* context, std::function<void()> refresh) {
    connect(&instance(), &Theme::changed, context, std::move(refresh));
}

void Theme::setStyle(QWidget* widget, const QString& tokens) {
    widget->setProperty(localStyleProperty, tokens);
    const QString css = resolve(tokens, mode());
    if (widget->styleSheet() != css) widget->setStyleSheet(css);
}

double Theme::contrast(const QColor& a, const QColor& b) {
    double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QString Theme::styleSheet() {
    QString css = R"(
QWidget { background: @panel@; color: @text@; }
QMainWindow, QDialog { background: @panel@; }
QMainWindow::separator { width: 5px; height: 5px; background: @line@; }
QMainWindow::separator:hover { background: @accent@; }
QTabBar { qproperty-drawBase: 0; }
QToolTip { background: @box@; color: @text@; border: 1px solid @line@; border-radius: 6px; padding: 4px 8px; }

QToolBar { background: @panel@; border: none; border-bottom: 1px solid @line@; spacing: 4px; padding: 4px 8px; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 5px 10px; color: @text@; }
QToolButton:hover { background: @itemHover@; border-color: @line@; }
QToolButton:focus { border: 2px solid @focus@; padding: 4px 9px; }
QToolButton:pressed { background: @line@; }
QToolButton:checked { background: @accentSoft@; color: @accent@; border-color: @accent@; font-weight: 600; }
QToolButton:checked:hover { background: @accentSoft@; border-color: @hover@; }
QToolButton:disabled { color: @disabled@; }
QToolButton#mcpStatusButton { padding: 2px 8px; color: @muted@; border-radius: 4px; }
QToolButton#mcpStatusButton:hover { color: @text@; background: @itemHover@; }
QToolButton#primaryAction { background: @accent@; color: @onAccent@; font-weight: 600; border-color: @accent@; padding: 5px 14px; }
QToolButton#primaryAction:hover { background: @hover@; border-color: @hover@; }
QToolButton#primaryAction:focus { border: 2px solid @text@; padding: 4px 13px; }
QToolButton#primaryAction:disabled { background: transparent; color: @disabled@; border-color: @line@; font-weight: 600; }
QToolButton#primaryAction[running="true"] { background: @danger@; color: @dangerText@; border-color: @error@; }
QToolButton#primaryAction[running="true"]:hover { background: @error@; color: #ffffff; border-color: @error@; }

QMenuBar { background: transparent; border: none; }
QMenuBar::item { background: transparent; padding: 5px 10px; border-radius: 6px; }
QMenuBar::item:selected { background: @itemHover@; }
QMenu { background: @box@; border: 1px solid @line@; border-radius: 8px; padding: 4px; }
QMenu::item { padding: 6px 22px; background: transparent; border-radius: 4px; }
QMenu::item:selected { background: @accentSoft@; color: @text@; }
QMenu::item:disabled { color: @disabled@; }
QMenu::separator { height: 1px; background: @line@; margin: 4px 6px; }

QStatusBar { background: @panel@; border-top: 1px solid @line@; min-height: 26px; }
QStatusBar::item { border: none; }
QStatusBar QLabel { background: transparent; padding-left: 8px; padding-right: 8px; }

QDockWidget { color: @text@; }
QDockWidget::title { background: @panel@; border-bottom: 1px solid @line@; padding: 6px 10px; font-weight: 600; }

QTabWidget::pane { border: 1px solid @line@; background: @panel@; top: -1px; }
QTabBar::tab { background: transparent; border: 1px solid transparent; border-bottom: none; border-top-left-radius: 6px; border-top-right-radius: 6px; padding: 6px 14px; margin-right: 2px; color: @muted@; }
QTabBar::tab:selected { background: @panel@; color: @text@; border-color: @line@; border-top: 2px solid @accent@; }
QTabBar::tab:hover { color: @text@; background: @itemHover@; }
QToolButton#tabClose { padding: 0px; border: none; border-radius: 4px; color: @muted@; font-size: 11pt; }
QToolButton#tabClose:hover { color: @text@; background: @itemHover@; }
QWidget#documentStrip { background: @panel@; border-bottom: 1px solid @line@; }
QTabBar#documentTabs { background: transparent; }
QTabBar#documentTabs::tab { background: transparent; border: none; border-right: 1px solid @line@; border-top: 2px solid transparent; border-radius: 0; padding: 7px 8px 7px 14px; margin: 0; color: @muted@; }
QTabBar#documentTabs::tab:selected { background: @bg@; color: @text@; border-top: 2px solid @accent@; }
QTabBar#documentTabs::tab:hover:!selected { background: @itemHover@; color: @text@; }
QToolBar#activityRailBar { background: @panel@; border: none; padding: 0; spacing: 0; }

QPushButton { background: @button@; border: 1px solid @line@; border-radius: 6px; padding: 6px 16px; min-width: 64px; color: @text@; }
QPushButton:hover { background: @itemHover@; border-color: @lineStrong@; }
QPushButton:focus { border: 2px solid @focus@; padding: 5px 15px; }
QPushButton[mcpConnected="true"] { border-color: @accent@; color: @accent@; font-weight: 600; }
QPushButton[link="true"] { background: transparent; border: none; color: @accent@; padding: 2px 8px; min-width: 0; }
QPushButton[link="true"]:hover { text-decoration: underline; background: transparent; }
QPushButton[link="true"]:focus { border: 2px solid @focus@; padding: 0 6px; }
QPushButton[link="true"]:disabled { color: @disabled@; }
QPushButton[ghost="true"] { background: transparent; border: 1px solid transparent; min-width: 0; padding: 4px 10px; }
QPushButton[ghost="true"]:hover { background: @itemHover@; border-color: @line@; }
QPushButton[danger="true"] { background: @danger@; color: @dangerText@; border-color: @error@; }
QPushButton[danger="true"]:hover { background: @error@; color: #ffffff; border-color: @error@; }
QPushButton#toastClose { background: transparent; border: none; min-width: 0; padding: 0; border-radius: 4px; color: @muted@; }
QPushButton#toastClose:hover { background: @itemHover@; color: @text@; }
QToolButton#drawerBack, QToolButton#drawerClose { border: 1px solid transparent; padding: 3px 6px; border-radius: 6px; }
QPushButton:pressed { background: @line@; }
QPushButton:disabled { color: @disabled@; border-color: @disabledBorder@; }
QPushButton#saveButton, QPushButton[accent="true"] { background: @accent@; color: @onAccent@; border-color: @accent@; font-weight: 600; }
QPushButton#saveButton:hover, QPushButton[accent="true"]:hover { background: @hover@; border-color: @hover@; }
QPushButton#saveButton:focus, QPushButton[accent="true"]:focus { border: 2px solid @text@; padding: 5px 15px; }
QPushButton#saveButton:disabled { background: @disabledAccent@; color: @disabledOnAccent@; border-color: @disabledAccent@; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
    background: @box@; border: 1px solid @line@; border-radius: 6px; padding: 5px 8px; min-height: 22px;
    selection-background-color: @accent@; selection-color: @onAccent@; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border: 2px solid @focus@; padding: 4px 7px; }
QListWidget:focus, QTableWidget:focus, QTreeWidget:focus { border: 2px solid @focus@; }
QCheckBox::indicator:focus, QRadioButton::indicator:focus { border: 2px solid @focus@; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: @disabled@; }
QSpinBox::up-button, QDoubleSpinBox::up-button,
QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border; width: 20px; border-left: 1px solid @line@; background: @button@; }
QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-position: top right; border-top-right-radius: 5px; }
QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-position: bottom right; border-bottom-right-radius: 5px; }
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(@arrowUp@); width: 10px; height: 6px; }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(@arrowDown@); width: 10px; height: 6px; }
/* A plain drop-down list (not the native popup over the current item, which this style sheet sizes wrong): every
   item is reachable, the list scrolls past maxVisibleItems. */
QComboBox { combobox-popup: 0; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox::down-arrow { image: url(@arrowDown@); width: 10px; height: 6px; }
QComboBox QAbstractItemView { background: @box@; border: 1px solid @line@; border-radius: 6px; selection-background-color: @accentSoft@; selection-color: @text@; outline: none; padding: 4px; }
QComboBox QAbstractItemView::item { min-height: 28px; padding: 4px 8px; border-radius: 4px; }

QCheckBox, QRadioButton { spacing: 8px; background: transparent; padding: 3px 0; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid @indicatorBorder@; border-radius: 4px; background: @box@; }
QCheckBox::indicator:hover { border-color: @accent@; }
QCheckBox::indicator:checked { background: @accent@; border-color: @accent@; image: url(@check@); }
QRadioButton::indicator { width: 16px; height: 16px; border: 1px solid @indicatorBorder@; border-radius: 8px; background: @box@; }
QRadioButton::indicator:hover { border-color: @accent@; }
QRadioButton::indicator:checked { background: @accent@; border-color: @accent@; image: url(@radio@); }
QCheckBox:disabled, QRadioButton:disabled { color: @disabled@; }

QGroupBox { border: 1px solid @line@; border-radius: 8px; margin-top: 14px; padding: 12px 10px 10px 10px; background: transparent; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 6px; color: @accent@; font-weight: 600; background: transparent; }

QListWidget, QTableWidget, QTreeWidget { background: @panel@; border: 1px solid @line@;
    alternate-background-color: @alternate@; outline: none; gridline-color: @line@; }
QListWidget::item:selected, QTableWidget::item:selected, QTreeWidget::item:selected { background: @selection@; color: @text@; }
QListWidget::item:hover, QTableWidget::item:hover, QTreeWidget::item:hover { background: @itemHover@; }
QHeaderView::section { background: @bg@; color: @muted@; border: none; border-bottom: 1px solid @line@; border-right: 1px solid @line@; padding: 5px 8px; font-weight: 600; }
QTableCornerButton::section { background: @bg@; border: none; }

QWidget#windowChrome { background: @chrome@; border-bottom: 1px solid @line@; }
QWidget#windowChrome QToolButton { padding: 4px; border-radius: 6px; }
QFileDialog QToolButton { padding: 3px; min-width: 24px; min-height: 24px; }
QToolButton#windowClose:hover { background: @error@; color: #ffffff; border-color: @error@; }
QLabel#windowTitle { color: @muted@; }
QWidget#explorerHeader, QWidget#explorerIdle { background: @panel@; }
QLabel#explorerTitle, QLabel#explorerIdleHeading { color: @muted@; }
QLabel#explorerIdleText { color: @muted@; }
QTreeWidget#explorerTree, QListWidget#explorerSuggestions { border: none; background: @panel@; }
QTreeWidget#explorerTree:focus, QListWidget#explorerSuggestions:focus { border: none; }
QTreeWidget#explorerTree::item { padding: 2px 0; }
QWidget#explorerHeader QToolButton, QToolButton#resetPropertyButton { padding: 2px; border-radius: 4px; }
QListWidget#explorerSuggestions::item { padding: 4px 2px; border-radius: 4px; }
QMenuBar#applicationMenu { background: transparent; spacing: 0; }
QMenuBar#applicationMenu::item { padding: 5px 8px; color: @muted@; border-radius: 6px; }
QMenuBar#applicationMenu::item:selected, QMenuBar#applicationMenu::item:pressed { background: @itemHover@; color: @text@; }
QToolButton#commandPaletteButton { background: @box@; border: 1px solid @line@; border-radius: 6px; padding: 0 12px; color: @muted@; text-align: left; }
QToolButton#commandPaletteButton:hover { border-color: @lineStrong@; color: @text@; }
QScrollArea { border: none; background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: @scrollbar@; min-height: 24px; border-radius: 4px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: @lineStrong@; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: @scrollbar@; min-width: 24px; border-radius: 4px; margin: 2px; }
QScrollBar::handle:horizontal:hover { background: @lineStrong@; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QProgressBar { background: @bg@; border: 1px solid @line@; border-radius: 4px; max-height: 8px; text-align: center; }
QProgressBar::chunk { background: @accent@; border-radius: 3px; }
QGraphicsView { border: none; background: @bg@; }
QLabel { background: transparent; }
QLabel#muted { color: @muted@; }
QLabel#heading, QLabel#drawerTitle { font-size: 11pt; font-weight: 600; }
QLabel#setupTitle { font-size: 16pt; font-weight: 600; }
QWidget#drawer { background: @panel@; border-left: 1px solid @line@; }
QSplitter::handle { background: @line@; }
QFrame#separator { background: @line@; max-height: 1px; }
)";
    return resolve(std::move(css), mode())
        .replace("@arrowUp@", arrowFile(true, muted()))
        .replace("@arrowDown@", arrowFile(false, muted()))
        .replace("@check@", checkFile(onAccent()))
        .replace("@radio@", radioFile(onAccent()));
}

void Theme::apply(QApplication& app, Mode mode) {
    Q_INIT_RESOURCE(branding);
    Q_INIT_RESOURCE(appicon);
    WheelGuard::install(app);
    app.setStyle("Fusion");
    app.setFont(uiFont(10));
    setMode(app, mode);
}

void Theme::setMode(QApplication& app, Mode mode) {
    auto& theme = instance();
    theme.mode_ = mode;
    QPalette palette;
    palette.setColor(QPalette::Window, background());
    palette.setColor(QPalette::Base, panel());
    palette.setColor(QPalette::AlternateBase, alternateColour.value(mode));
    palette.setColor(QPalette::Button, buttonColour.value(mode));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
        palette.setColor(role, text());
        palette.setColor(QPalette::Disabled, role, disabledColour.value(mode));
    }
    palette.setColor(QPalette::PlaceholderText, muted());
    palette.setColor(QPalette::ToolTipBase, box());
    palette.setColor(QPalette::Highlight, accent());
    palette.setColor(QPalette::HighlightedText, onAccent());
    palette.setColor(QPalette::Link, accent());
    palette.setColor(QPalette::LinkVisited, accentHover());
    app.setPalette(palette);
    app.setStyleSheet(styleSheet());
    for (auto* widget : QApplication::allWidgets()) {
        const QVariant tokens = widget->property(localStyleProperty);
        if (tokens.isValid()) setStyle(widget, tokens.toString());
    }
    emit theme.changed();
}
