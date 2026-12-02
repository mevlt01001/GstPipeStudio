// commandpalette.h – Ctrl+K quick command & action launcher.
#pragma once

#include <QDialog>
#include <QList>

class QAction;
class QLineEdit;
class QListWidget;

class CommandPalette final : public QDialog {
    Q_OBJECT
public:
    explicit CommandPalette(const QList<QAction*>& actions, QWidget* parent = nullptr);

    void openCentered(QWidget* anchor);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void populate(const QString& filter);
    void runSelected();

    QList<QAction*> actions_;
    QLineEdit* search_ = nullptr;
    QListWidget* list_ = nullptr;
};
