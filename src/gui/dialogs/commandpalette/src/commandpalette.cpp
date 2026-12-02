// commandpalette.cpp – Ctrl+K quick command & action launcher.
#include "commandpalette.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

#include "icons.h"
#include "theme.h"

CommandPalette::CommandPalette(const QList<QAction*>& actions, QWidget* parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint), actions_(actions) {
    setObjectName("commandPalette");
    setFixedWidth(520);
    setMaximumHeight(420);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    auto* searchRow = new QHBoxLayout;
    searchRow->setSpacing(8);
    auto* iconLabel = new QLabel(this);
    iconLabel->setPixmap(Icons::icon(Icons::Name::Search, Theme::muted(), 16).pixmap(16, 16));
    search_ = new QLineEdit(this);
    search_->setObjectName("commandPaletteSearch");
    search_->setPlaceholderText("Type a command or action…");
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    searchRow->addWidget(iconLabel);
    searchRow->addWidget(search_, 1);
    root->addLayout(searchRow);

    list_ = new QListWidget(this);
    list_->setObjectName("commandPaletteList");
    list_->setUniformItemSizes(true);
    list_->setMinimumHeight(240);
    root->addWidget(list_, 1);

    auto* hint = new QLabel("Enter to run  ·  Up/Down to navigate  ·  Esc to close", this);
    hint->setObjectName("muted");
    root->addWidget(hint);

    Theme::setStyle(this,
        "QDialog#commandPalette { background: @box@; border: 1px solid @line@; border-radius: 10px; }"
        "QListWidget#commandPaletteList { background: transparent; border: none; }"
        "QListWidget#commandPaletteList::item { padding: 7px 10px; border-radius: 6px; }"
        "QListWidget#commandPaletteList::item:selected { background: @selection@; color: @text@; }");

    connect(search_, &QLineEdit::textChanged, this, &CommandPalette::populate);
    connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { runSelected(); });
    populate(QString());
}

void CommandPalette::openCentered(QWidget* anchor) {
    search_->clear();
    populate(QString());
    if (anchor) {
        const QPoint topLeft = anchor->mapToGlobal(QPoint((anchor->width() - width()) / 2, 56));
        move(topLeft);
    }
    show();
    search_->setFocus();
}

void CommandPalette::populate(const QString& filter) {
    list_->clear();
    const QString needle = filter.trimmed().toLower();
    for (QAction* act : actions_) {
        if (!act || !act->isEnabled()) continue;
        QString label = act->text();
        label.remove('&');
        if (label.isEmpty()) continue;
        const QString shortcut = act->shortcut().toString(QKeySequence::NativeText);
        if (!needle.isEmpty() && !label.toLower().contains(needle) && !shortcut.toLower().contains(needle)) continue;
        const QString display = shortcut.isEmpty() ? label : QString("%1    [%2]").arg(label, shortcut);
        auto* item = new QListWidgetItem(display, list_);
        item->setData(Qt::UserRole, QVariant::fromValue(static_cast<QObject*>(act)));
    }
    if (list_->count() > 0) list_->setCurrentRow(0);
}

void CommandPalette::runSelected() {
    QListWidgetItem* item = list_->currentItem();
    if (!item) return;
    auto* act = qobject_cast<QAction*>(item->data(Qt::UserRole).value<QObject*>());
    close();
    if (act && act->isEnabled()) act->trigger();
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event) {
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Down) {
            const int next = qMin(list_->currentRow() + 1, list_->count() - 1);
            if (next >= 0) list_->setCurrentRow(next);
            return true;
        }
        if (key->key() == Qt::Key_Up) {
            const int prev = qMax(list_->currentRow() - 1, 0);
            if (list_->count() > 0) list_->setCurrentRow(prev);
            return true;
        }
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            runSelected();
            return true;
        }
        if (key->key() == Qt::Key_Escape) {
            close();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
