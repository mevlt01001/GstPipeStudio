// activityrail.cpp – 48px left vertical navigation rail.
#include "activityrail.h"

#include <QToolButton>
#include <QVBoxLayout>

#include "icons.h"
#include "theme.h"

ActivityRail::ActivityRail(QWidget* parent) : QWidget(parent) {
    setObjectName("activityRail");
    setAttribute(Qt::WA_StyledBackground);
    setFixedWidth(48);

    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(6, 8, 6, 8);
    col->setSpacing(6);

    auto makeBtn = [&](const QString& name, const QString& tip, bool checkable) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(name);
        btn->setToolTip(tip);
        btn->setAccessibleName(tip);
        btn->setCheckable(checkable);
        btn->setFixedSize(36, 36);
        btn->setIconSize(QSize(20, 20));
        return btn;
    };

    explorer_ = makeBtn("railExplorer", "Explorer", true);
    elements_ = makeBtn("railElements", "Add element (Ctrl+E)", false);
    templates_ = makeBtn("railTemplates", "Add template (Ctrl+T)", false);
    plugins_ = makeBtn("railPlugins", "Add custom plugin", false);
    mcp_ = makeBtn("railMcp", "MCP Inspector", true);
    theme_ = makeBtn("railTheme", "Toggle Light / Dark theme", false);
    settings_ = makeBtn("railSettings", "Preferences & Help", false);

    col->addWidget(explorer_);
    col->addWidget(elements_);
    col->addWidget(templates_);
    col->addWidget(plugins_);
    col->addWidget(mcp_);
    col->addStretch(1);
    col->addWidget(theme_);
    col->addWidget(settings_);

    Theme::setStyle(this,
        "QWidget#activityRail { background: @panel@; border-right: 1px solid @line@; }"
        "QWidget#activityRail QToolButton { background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 0; }"
        "QWidget#activityRail QToolButton:hover { background: @itemHover@; }"
        "QWidget#activityRail QToolButton:checked { background: @accentSoft@; border-color: transparent; }");

    refreshIcons();
    Theme::onChanged(this, [this] { refreshIcons(); });

    connect(explorer_, &QToolButton::clicked, this, &ActivityRail::explorerToggled);
    connect(elements_, &QToolButton::clicked, this, &ActivityRail::addElementRequested);
    connect(templates_, &QToolButton::clicked, this, &ActivityRail::addTemplateRequested);
    connect(plugins_, &QToolButton::clicked, this, &ActivityRail::addPluginRequested);
    connect(mcp_, &QToolButton::clicked, this, &ActivityRail::mcpToggled);
    connect(theme_, &QToolButton::clicked, this, &ActivityRail::themeToggled);
    connect(settings_, &QToolButton::clicked, this, &ActivityRail::settingsRequested);
}

void ActivityRail::setExplorerChecked(bool checked) {
    explorer_->setChecked(checked);
    refreshIcons();
}

void ActivityRail::setMcpChecked(bool checked) {
    mcp_->setChecked(checked);
    refreshIcons();
}

void ActivityRail::refreshIcons() {
    explorer_->setIcon(Icons::icon(Icons::Name::Folder, explorer_->isChecked() ? Theme::accent() : Theme::muted(), 20));
    elements_->setIcon(Icons::icon(Icons::Name::Elements, Theme::muted(), 20));
    templates_->setIcon(Icons::icon(Icons::Name::Template, Theme::muted(), 20));
    plugins_->setIcon(Icons::icon(Icons::Name::Plugin, Theme::muted(), 20));
    mcp_->setIcon(Icons::icon(Icons::Name::Mcp, mcp_->isChecked() ? Theme::accent() : Theme::muted(), 20));
    theme_->setIcon(Icons::icon(Theme::mode() == Theme::Mode::Dark ? Icons::Name::Sun : Icons::Name::Moon, Theme::muted(), 20));
    settings_->setIcon(Icons::icon(Icons::Name::Settings, Theme::muted(), 20));
}
