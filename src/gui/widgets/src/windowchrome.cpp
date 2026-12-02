// windowchrome.cpp – unified 48px CommandBar implementation.
#include "windowchrome.h"

#include <QAction>
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>
#include <QWindow>

#include "icons.h"
#include "theme.h"

WindowChrome::WindowChrome(QMainWindow* window, QMenuBar* menu, QTabBar* docTabs, const CommandBarActions& actions)
    : QWidget(window), window_(window) {
    setObjectName("windowChrome");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(48);

    // Keep the QMenuBar hidden so all top-level QMenu/QAction shortcuts remain active while the UI uses the hamburger menu.
    menu->setObjectName("applicationMenu");
    menu->setParent(this);
    menu->hide();

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 6, 8, 6);
    row->setSpacing(6);

    auto* logo = new QLabel(this);
    logo->setPixmap(QIcon(":/brand/gstpipestudio.png").pixmap(22, 22));
    logo->setFixedSize(24, 24);
    logo->setAlignment(Qt::AlignCenter);
    row->addWidget(logo);

    menuButton_ = new QToolButton(this);
    menuButton_->setObjectName("applicationMenuButton");
    menuButton_->setToolTip("Menu");
    menuButton_->setAccessibleName("Application menu");
    menuButton_->setFixedSize(30, 30);
    menuButton_->setPopupMode(QToolButton::InstantPopup);
    auto* appMenu = new QMenu(menuButton_);
    for (QAction* top : menu->actions()) {
        if (top->menu()) appMenu->addMenu(top->menu());
        else appMenu->addAction(top);
    }
    menuButton_->setMenu(appMenu);
    row->addWidget(menuButton_);

    if (docTabs) {
        docTabs->setExpanding(false);
        docTabs->setMaximumHeight(34);
        row->addWidget(docTabs, 0);
    }

    if (actions.newTab) {
        auto* newTabBtn = new QToolButton(this);
        newTabBtn->setObjectName("newTabButton");
        newTabBtn->setFixedSize(28, 28);
        bindActionButton(newTabBtn, actions.newTab, true);
        newTabBtn->setToolTip("New pipeline (Ctrl+N)");
        Theme::onChanged(newTabBtn, [newTabBtn] { newTabBtn->setIcon(Icons::plus(Theme::muted(), 15)); });
        newTabBtn->setIcon(Icons::plus(Theme::muted(), 15));
        row->addWidget(newTabBtn);
    }

    row->addStretch(1);

    paletteButton_ = new QToolButton(this);
    paletteButton_->setObjectName("commandPaletteButton");
    paletteButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    paletteButton_->setText("Search elements, commands…   Ctrl+K");
    paletteButton_->setToolTip("Command Palette (Ctrl+K)");
    paletteButton_->setFixedHeight(32);
    paletteButton_->setMinimumWidth(220);
    paletteButton_->setMaximumWidth(360);
    paletteButton_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    Theme::setStyle(paletteButton_,
        "QToolButton#commandPaletteButton { background: @box@; border: 1px solid @line@; border-radius: 6px; "
        "padding: 0 12px; color: @muted@; text-align: left; }"
        "QToolButton#commandPaletteButton:hover { border-color: @lineStrong@; color: @text@; }");
    connect(paletteButton_, &QToolButton::clicked, this, &WindowChrome::commandPaletteRequested);
    row->addWidget(paletteButton_, 1);

    row->addStretch(1);

    auto makeSep = [this] {
        auto* sep = new QFrame(this);
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedWidth(1);
        sep->setFixedHeight(20);
        Theme::setStyle(sep, "background: @line@; border: none;");
        return sep;
    };

    if (actions.undo) {
        auto* undoBtn = new QToolButton(this);
        undoBtn->setObjectName("undoButton");
        undoBtn->setFixedSize(30, 30);
        bindActionButton(undoBtn, actions.undo, true);
        auto syncUndo = [undoBtn] {
            undoBtn->setIcon(Icons::icon(Icons::Name::Undo, undoBtn->isEnabled() ? Theme::text() : Theme::muted(), 16));
        };
        syncUndo();
        Theme::onChanged(undoBtn, syncUndo);
        connect(actions.undo, &QAction::changed, undoBtn, syncUndo);
        row->addWidget(undoBtn);
    }

    if (actions.redo) {
        auto* redoBtn = new QToolButton(this);
        redoBtn->setObjectName("redoButton");
        redoBtn->setFixedSize(30, 30);
        bindActionButton(redoBtn, actions.redo, true);
        auto syncRedo = [redoBtn] {
            redoBtn->setIcon(Icons::icon(Icons::Name::Redo, redoBtn->isEnabled() ? Theme::text() : Theme::muted(), 16));
        };
        syncRedo();
        Theme::onChanged(redoBtn, syncRedo);
        connect(actions.redo, &QAction::changed, redoBtn, syncRedo);
        row->addWidget(redoBtn);
    }

    row->addWidget(makeSep());

    if (actions.exportLib) {
        auto* exportBtn = new QToolButton(this);
        exportBtn->setObjectName("exportSharedButton");
        exportBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bindActionButton(exportBtn, actions.exportLib, false);
        exportBtn->setText("Export .so");
        auto syncExport = [exportBtn] {
            exportBtn->setIcon(Icons::icon(Icons::Name::Export, exportBtn->isEnabled() ? Theme::text() : Theme::muted(), 15));
        };
        syncExport();
        Theme::onChanged(exportBtn, syncExport);
        connect(actions.exportLib, &QAction::changed, exportBtn, syncExport);
        row->addWidget(exportBtn);
    }

    if (actions.validate) {
        auto* valBtn = new QToolButton(this);
        valBtn->setObjectName("validateButton");
        valBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bindActionButton(valBtn, actions.validate, false);
        valBtn->setText("Validate");
        auto syncVal = [valBtn] {
            valBtn->setIcon(Icons::icon(Icons::Name::Validate, valBtn->isEnabled() ? Theme::text() : Theme::muted(), 15));
        };
        syncVal();
        Theme::onChanged(valBtn, syncVal);
        connect(actions.validate, &QAction::changed, valBtn, syncVal);
        row->addWidget(valBtn);
    }

    if (actions.run) {
        auto* runBtn = new QToolButton(this);
        runBtn->setObjectName("primaryAction");
        runBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bindActionButton(runBtn, actions.run, false);
        auto syncRun = [runBtn, act = actions.run] {
            const bool running = act->text().compare("Stop", Qt::CaseInsensitive) == 0;
            runBtn->setProperty("running", running);
            runBtn->setText(running ? "Stop" : "Run");
            runBtn->setIcon(Icons::icon(running ? Icons::Name::Stop : Icons::Name::Play,
                                        running ? Theme::error() : Theme::onAccent(), 14));
            runBtn->style()->unpolish(runBtn);
            runBtn->style()->polish(runBtn);
        };
        syncRun();
        Theme::onChanged(runBtn, syncRun);
        connect(actions.run, &QAction::changed, runBtn, syncRun);
        row->addWidget(runBtn);
    }

    row->addWidget(makeSep());

    if (actions.lightTheme) {
        themeButton_ = new QToolButton(this);
        themeButton_->setObjectName("themeToggleButton");
        themeButton_->setFixedSize(30, 30);
        bindActionButton(themeButton_, actions.lightTheme, true);
        row->addWidget(themeButton_);
    }

    auto makeWinBtn = [&](const QString& name, const QString& tip, auto action) {
        auto* b = new QToolButton(this);
        b->setObjectName(name);
        b->setAccessibleName(tip);
        b->setToolTip(tip);
        b->setFixedSize(28, 28);
        row->addWidget(b);
        connect(b, &QToolButton::clicked, this, action);
        return b;
    };
    minimizeButton_ = makeWinBtn("windowMinimize", "Minimize", [this] { window_->showMinimized(); });
    maximizeButton_ = makeWinBtn("windowMaximize", "Maximize / restore", [this] { toggleMaximized(); });
    closeButton_ = makeWinBtn("windowClose", "Close", [this] { window_->close(); });

    auto refreshIcons = [this] {
        menuButton_->setIcon(Icons::icon(Icons::Name::Menu, Theme::text(), 16));
        paletteButton_->setIcon(Icons::icon(Icons::Name::Search, Theme::muted(), 14));
        if (themeButton_) {
            themeButton_->setIcon(Icons::icon(Theme::mode() == Theme::Mode::Dark ? Icons::Name::Sun : Icons::Name::Moon, Theme::muted(), 16));
        }
        minimizeButton_->setIcon(Icons::icon(Icons::Name::Minimize, Theme::muted(), 14));
        maximizeButton_->setIcon(Icons::icon(window_->isMaximized() ? Icons::Name::Restore : Icons::Name::Maximize, Theme::muted(), 14));
        closeButton_->setIcon(Icons::icon(Icons::Name::Close, Theme::muted(), 14));
    };
    refreshIcons();
    Theme::onChanged(this, refreshIcons);
    connect(window, &QWidget::windowTitleChanged, maximizeButton_, refreshIcons);
    qApp->installEventFilter(this);
}

void WindowChrome::bindActionButton(QToolButton* btn, QAction* action, bool iconOnly) {
    btn->setToolTip(action->toolTip().isEmpty() ? action->text().remove('&') : action->toolTip());
    btn->setEnabled(action->isEnabled());
    if (action->isCheckable()) {
        btn->setCheckable(true);
        btn->setChecked(action->isChecked());
    }
    if (!iconOnly) btn->setText(action->text().remove('&'));
    connect(btn, &QToolButton::clicked, action, &QAction::trigger);
    connect(action, &QAction::changed, btn, [btn, action, iconOnly] {
        btn->setEnabled(action->isEnabled());
        if (action->isCheckable()) btn->setChecked(action->isChecked());
        if (!iconOnly) btn->setText(action->text().remove('&'));
    });
}

void WindowChrome::toggleMaximized() {
    window_->isMaximized() ? window_->showNormal() : window_->showMaximized();
}

void WindowChrome::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && window_->windowHandle())
        window_->windowHandle()->startSystemMove();
}

void WindowChrome::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton)
        toggleMaximized();
}

bool WindowChrome::eventFilter(QObject* watched, QEvent* event) {
    if (watched == window_ && event->type() == QEvent::WindowStateChange) {
        maximizeButton_->setIcon(Icons::icon(window_->isMaximized() ? Icons::Name::Restore : Icons::Name::Maximize, Theme::muted(), 14));
    }
    return QWidget::eventFilter(watched, event);
}
