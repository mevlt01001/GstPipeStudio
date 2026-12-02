// activityrail.h – 48px left vertical navigation rail.
#pragma once

#include <QWidget>

class QToolButton;

class ActivityRail final : public QWidget {
    Q_OBJECT
public:
    explicit ActivityRail(QWidget* parent = nullptr);

    void setExplorerChecked(bool checked);
    void setMcpChecked(bool checked);

signals:
    void explorerToggled();
    void addElementRequested();
    void addTemplateRequested();
    void addPluginRequested();
    void mcpToggled();
    void themeToggled();
    void settingsRequested();

private:
    void refreshIcons();

    QToolButton* explorer_ = nullptr;
    QToolButton* elements_ = nullptr;
    QToolButton* templates_ = nullptr;
    QToolButton* plugins_ = nullptr;
    QToolButton* mcp_ = nullptr;
    QToolButton* theme_ = nullptr;
    QToolButton* settings_ = nullptr;
};
