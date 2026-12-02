// windowchrome.h – the window's 48px command bar: the logo, the menus (File, Edit, View, Pipeline, Help) one click
// away, the Ctrl+K palette trigger, Undo/Redo, Export .so, Validate, Run, the theme switch and the window buttons.
// Each button mirrors its command: enabled, text and tooltip follow the QAction.
#pragma once

#include <QWidget>

#include "icons.h"

class QAction;
class QMainWindow;
class QMenuBar;
class QToolButton;

class WindowChrome final : public QWidget {
    Q_OBJECT
public:
    struct CommandBarActions {
        QAction* undo = nullptr;
        QAction* redo = nullptr;
        QAction* exportLib = nullptr;
        QAction* validate = nullptr;
        QAction* run = nullptr;
        QAction* lightTheme = nullptr;
    };

    WindowChrome(QMainWindow* window, QMenuBar* menu, const CommandBarActions& actions);

signals:
    void commandPaletteRequested();

protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;  // the window's state: the maximize button's icon

private:
    void toggleMaximized();
    // A button that runs action and mirrors it; with a text it shows label (else the action's text) beside the icon.
    // The icon is drawn muted while the action is disabled and again on a theme change.
    QToolButton* commandButton(const QString& name, QAction* action, Icons::Name icon, bool withText, const QString& label = {});
    void refreshIcons();

    QMainWindow* window_;
    QToolButton* paletteButton_ = nullptr;
    QToolButton* themeButton_ = nullptr;
    QToolButton* minimizeButton_ = nullptr;
    QToolButton* maximizeButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
};
