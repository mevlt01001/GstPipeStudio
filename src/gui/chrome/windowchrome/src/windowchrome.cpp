// windowchrome.cpp – see windowchrome.h.
#include "windowchrome.h"

#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>
#include <QWindow>

#include "theme.h"

namespace {

QString plain(const QAction* action) { return action->text().remove('&'); }

QFrame* separator(QWidget* parent) {
    auto* sep = new QFrame(parent);
    sep->setFrameShape(QFrame::VLine);
    sep->setFixedSize(1, 20);
    Theme::setStyle(sep, "background: @line@; border: none;");
    return sep;
}

}  // namespace

WindowChrome::WindowChrome(QMainWindow* window, QMenuBar* menu, const CommandBarActions& actions)
    : QWidget(window), window_(window) {
    setObjectName("windowChrome");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(48);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 6, 8, 6);
    row->setSpacing(6);

    auto* logo = new QLabel(this);
    logo->setPixmap(QIcon(":/brand/gstpipestudio.png").pixmap(22, 22));
    logo->setFixedSize(24, 24);
    logo->setAlignment(Qt::AlignCenter);
    row->addWidget(logo);

    // The menus themselves, one click away: File, Edit, View, Pipeline, Help.
    menu->setObjectName("applicationMenu");
    menu->setNativeMenuBar(false);
    menu->setParent(this);
    menu->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    row->addWidget(menu);

    row->addStretch(1);

    paletteButton_ = new QToolButton(this);
    paletteButton_->setObjectName("commandPaletteButton");
    paletteButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    paletteButton_->setText("Search commands…   Ctrl+K");
    paletteButton_->setToolTip("Command palette (Ctrl+K)");
    paletteButton_->setFixedHeight(32);
    paletteButton_->setMinimumWidth(220);
    paletteButton_->setMaximumWidth(360);
    paletteButton_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(paletteButton_, &QToolButton::clicked, this, &WindowChrome::commandPaletteRequested);
    row->addWidget(paletteButton_, 1);

    row->addStretch(1);

    if (actions.undo) row->addWidget(commandButton("undoButton", actions.undo, Icons::Name::Undo, false));
    if (actions.redo) row->addWidget(commandButton("redoButton", actions.redo, Icons::Name::Redo, false));
    row->addWidget(separator(this));
    if (actions.exportLib) row->addWidget(commandButton("exportSharedButton", actions.exportLib, Icons::Name::Export, true, "Export .so"));
    if (actions.validate) row->addWidget(commandButton("validateButton", actions.validate, Icons::Name::Validate, true));

    if (actions.run) {
        QAction* run = actions.run;
        auto* runBtn = new QToolButton(this);
        runBtn->setObjectName("primaryAction");
        runBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        connect(runBtn, &QToolButton::clicked, run, &QAction::trigger);
        auto sync = [runBtn, run] {
            const bool running = plain(run).compare("Stop", Qt::CaseInsensitive) == 0;
            runBtn->setEnabled(run->isEnabled());
            runBtn->setText(running ? "Stop" : "Run");
            runBtn->setToolTip(run->toolTip());  // when it is off, it says why
            runBtn->setProperty("running", running);
            const QColor tint = running ? Theme::error() : run->isEnabled() ? Theme::onAccent() : Theme::muted();
            runBtn->setIcon(Icons::icon(running ? Icons::Name::Stop : Icons::Name::Play, tint, 14));
            runBtn->style()->unpolish(runBtn);
            runBtn->style()->polish(runBtn);
        };
        sync();
        Theme::onChanged(runBtn, sync);
        connect(run, &QAction::changed, runBtn, sync);
        row->addWidget(runBtn);
    }

    row->addWidget(separator(this));

    // A switch, not a state: it shows the theme it goes to and is never drawn pressed.
    if (QAction* light = actions.lightTheme) {
        themeButton_ = new QToolButton(this);
        themeButton_->setObjectName("themeToggleButton");
        themeButton_->setFixedSize(30, 30);
        connect(themeButton_, &QToolButton::clicked, light, &QAction::trigger);
        row->addWidget(themeButton_);
    }

    auto windowButton = [&](const QString& name, const QString& tip, auto action) {
        auto* b = new QToolButton(this);
        b->setObjectName(name);
        b->setAccessibleName(tip);
        b->setToolTip(tip);
        b->setFixedSize(28, 28);
        row->addWidget(b);
        connect(b, &QToolButton::clicked, this, action);
        return b;
    };
    minimizeButton_ = windowButton("windowMinimize", "Minimize", [this] { window_->showMinimized(); });
    maximizeButton_ = windowButton("windowMaximize", "Maximize / restore", [this] { toggleMaximized(); });
    closeButton_ = windowButton("windowClose", "Close", [this] { window_->close(); });

    refreshIcons();
    Theme::onChanged(this, [this] { refreshIcons(); });
    window_->installEventFilter(this);
}

QToolButton* WindowChrome::commandButton(const QString& name, QAction* action, Icons::Name icon, bool withText, const QString& label) {
    auto* btn = new QToolButton(this);
    btn->setObjectName(name);
    if (withText) btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    else btn->setFixedSize(30, 30);
    connect(btn, &QToolButton::clicked, action, &QAction::trigger);
    auto sync = [btn, action, icon, withText, label] {
        btn->setEnabled(action->isEnabled());
        btn->setToolTip(action->toolTip().isEmpty() ? plain(action) : action->toolTip());
        if (withText) btn->setText(label.isEmpty() ? plain(action) : label);
        btn->setIcon(Icons::icon(icon, action->isEnabled() ? Theme::text() : Theme::muted(), withText ? 15 : 16));
    };
    sync();
    Theme::onChanged(btn, sync);
    connect(action, &QAction::changed, btn, sync);
    return btn;
}

void WindowChrome::refreshIcons() {
    const bool dark = Theme::mode() == Theme::Mode::Dark;
    paletteButton_->setIcon(Icons::icon(Icons::Name::Search, Theme::muted(), 14));
    if (themeButton_) {
        themeButton_->setIcon(Icons::icon(dark ? Icons::Name::Sun : Icons::Name::Moon, Theme::muted(), 16));
        themeButton_->setToolTip(dark ? "Switch to the light theme" : "Switch to the dark theme");
    }
    minimizeButton_->setIcon(Icons::icon(Icons::Name::Minimize, Theme::muted(), 14));
    maximizeButton_->setIcon(Icons::icon(window_->isMaximized() ? Icons::Name::Restore : Icons::Name::Maximize, Theme::muted(), 14));
    closeButton_->setIcon(Icons::icon(Icons::Name::Close, Theme::muted(), 14));
}

void WindowChrome::toggleMaximized() { window_->isMaximized() ? window_->showNormal() : window_->showMaximized(); }

void WindowChrome::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && window_->windowHandle()) window_->windowHandle()->startSystemMove();
}

void WindowChrome::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) toggleMaximized();
}

bool WindowChrome::eventFilter(QObject* watched, QEvent* event) {
    if (watched == window_ && event->type() == QEvent::WindowStateChange) refreshIcons();
    return QWidget::eventFilter(watched, event);
}
