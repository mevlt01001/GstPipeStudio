// activityrail.h – the 48px rail at the window's left edge: the views (Explorer, Plugins, MCP), each lit while it is
// open, the Add element and Add template pickers, and Preferences & Help.
#pragma once

#include <QWidget>

class QToolButton;

class ActivityRail final : public QWidget {
    Q_OBJECT
public:
    explicit ActivityRail(QWidget* parent = nullptr);

    void setExplorerChecked(bool checked);
    void setPluginsChecked(bool checked);
    void setMcpChecked(bool checked);

signals:
    void explorerToggled();
    void addElementRequested();
    void addTemplateRequested();
    void pluginsToggled();
    void mcpToggled();
    void settingsRequested();

private:
    void refreshIcons();

    QToolButton* explorer_ = nullptr;
    QToolButton* elements_ = nullptr;
    QToolButton* templates_ = nullptr;
    QToolButton* plugins_ = nullptr;
    QToolButton* mcp_ = nullptr;
    QToolButton* settings_ = nullptr;
};
