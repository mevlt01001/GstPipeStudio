// windowchrome.h – unified 48px CommandBar: app menu, document tabs, Ctrl+K palette trigger, execution & window controls.
#pragma once

#include <QWidget>

class QAction;
class QMainWindow;
class QMenuBar;
class QTabBar;
class QToolButton;

class WindowChrome final : public QWidget {
    Q_OBJECT
public:
    struct CommandBarActions {
        QAction* newTab = nullptr;
        QAction* undo = nullptr;
        QAction* redo = nullptr;
        QAction* exportLib = nullptr;
        QAction* validate = nullptr;
        QAction* run = nullptr;
        QAction* lightTheme = nullptr;
    };

    WindowChrome(QMainWindow* window, QMenuBar* menu, QTabBar* docTabs, const CommandBarActions& actions);

signals:
    void commandPaletteRequested();

protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;

private:
    void toggleMaximized();
    void bindActionButton(QToolButton* btn, QAction* action, bool iconOnly);

    QMainWindow* window_;
    QToolButton* menuButton_ = nullptr;
    QToolButton* paletteButton_ = nullptr;
    QToolButton* themeButton_ = nullptr;
    QToolButton* minimizeButton_ = nullptr;
    QToolButton* maximizeButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
};
