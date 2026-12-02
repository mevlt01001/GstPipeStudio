// renamedelegate.h – a row of the Explorer renamed in place (F2): every keystroke checked, the reason a name is refused
// shown, and Enter refused until the name can be; the rename itself runs once the editor has closed.
#pragma once

#include <QKeyEvent>
#include <QLineEdit>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolTip>

#include "exploreroperations.h"
#include "theme.h"

// The rename runs after the editor closed because it rebuilds the rows the editor sits in.
class RenameDelegate : public QStyledItemDelegate {
public:
    RenameDelegate(ExplorerOperations& operations, int entryRole, QObject* parent)
        : QStyledItemDelegate(parent), operations_(operations), entryRole_(entryRole) {}

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        auto* line = new QLineEdit(parent);
        line->setObjectName("explorerRenameEditor");
        const ExplorerEntry entry = index.data(entryRole_).value<ExplorerEntry>();
        connect(line, &QLineEdit::textEdited, line, [this, line, entry] { show(line, operations_.nameError(entry, line->text())); });
        return line;
    }

    // The name without its ending is selected (once the view has selected all of it): typing keeps .conf.
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        auto* line = static_cast<QLineEdit*>(editor);
        const ExplorerEntry entry = index.data(entryRole_).value<ExplorerEntry>();
        line->setText(entry.name);
        const int dot = entry.onDisk() ? entry.name.lastIndexOf('.') : -1;
        QTimer::singleShot(0, line, [line, length = dot > 0 ? dot : entry.name.size()] { line->setSelection(0, length); });
    }

    void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override {
        const QString wanted = static_cast<QLineEdit*>(editor)->text();
        const ExplorerEntry entry = index.data(entryRole_).value<ExplorerEntry>();
        if (wanted == entry.name || !operations_.nameError(entry, wanted).isEmpty()) return;
        QTimer::singleShot(0, parent(), [operations = &operations_, entry, wanted] { operations->rename(entry, wanted); });
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        auto* line = qobject_cast<QLineEdit*>(object);
        if (line && event->type() == QEvent::KeyPress && !line->property("refused").toString().isEmpty()) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter) return true;
        }
        return QStyledItemDelegate::eventFilter(object, event);
    }

private:
    static void show(QLineEdit* line, const QString& error) {
        line->setProperty("refused", error);
        line->setToolTip(error);
        Theme::setStyle(line, error.isEmpty() ? QString() : "border: 1px solid @error@;");
        if (!error.isEmpty()) QToolTip::showText(line->mapToGlobal(QPoint(0, line->height())), error, line);
    }

    ExplorerOperations& operations_;
    int entryRole_;  // where a row keeps its ExplorerEntry
};
