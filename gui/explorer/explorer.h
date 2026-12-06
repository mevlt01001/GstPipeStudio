// explorer.h – a view of the window, as IDEs have it: a header (its name and its buttons: New pipeline, New folder,
// Refresh, Collapse all), a filter and one tree of sections (ExplorerSource), each row an ExplorerEntry drawn by
// ExplorerLook. With one section the tree is that section's rows and the header is its header. A section with nothing
// open (no project yet) shows what it offers instead: Open project folder, New project and the projects it knows.
// It follows the editor: the front tab's file is selected and revealed, open files are bold,
// unsaved ones carry a dot, and the title counts the unsaved tabs. Double click or Enter opens, F2 renames in place
// with live validation, Del moves to the trash, and the right click offers what the row's section supports; every
// one of these is a FileOperations call. Watched folders are read again 150 ms after they settle, and a section that
// did not change is not rebuilt, so expanded folders and the selection stay.
#pragma once

#include <QFileSystemWatcher>
#include <QList>
#include <QSet>
#include <QTimer>
#include <QWidget>

#include "explorerentry.h"
#include "explorersource.h"

class ExplorerOperations;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class Explorer : public QWidget {
    Q_OBJECT
public:
    static constexpr int kSettleMs = 150;

    // name: what the view is called ("Explorer", "Plugins"): its header while its section has nothing to say.
    Explorer(const QString& name, const QList<ExplorerSource*>& sections, ExplorerOperations& operations, QWidget* parent = nullptr);

    void present(const EditorState& editor);  // what the editor shows now; the window tells after every change
    void refresh();                           // every section read again now
    void refreshSoon();                       // read again once a burst of changes settles (files were written)
    QString title() const;                    // the panel's title: "Explorer", or "Explorer · 2 unsaved"
    QTreeWidget* tree() const { return tree_; }
    QLineEdit* filter() const { return filter_; }
    QListWidget* suggestions() const { return suggestions_; }  // the projects offered while none is open
    bool idle() const;                                          // nothing open: the offers are shown, not the tree
    ExplorerEntry entryOf(const QTreeWidgetItem* item) const;  // a row's entry, with the editor's state on it
    QTreeWidgetItem* itemOf(const QString& entryId) const;     // the row of an entry (ExplorerEntry::id), null if none

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;  // Del in the tree

private:
    struct Section {
        ExplorerSource* source;
        QTreeWidgetItem* header;
        ExplorerEntry head;              // its header as last built
        QList<ExplorerEntry> entries;    // its rows as last built
        QSet<QString> expanded;          // the rows the user opened, kept while they are not shown (another project)
        bool built = false;
    };
    QWidget* makeHeader();
    QWidget* makeIdlePage();
    void showHeader();               // the header's words and buttons, and the tree or the offers, for what is open now
    void act(ExplorerAction action, const ExplorerEntry& entry, ExplorerSource* source);  // a button's or menu's choice
    void reread(ExplorerSource* source);  // Refresh: the section reads again what it does not watch
    void reload(Section& section);  // asks the section; rebuilds its rows only when they changed
    void fill(QTreeWidgetItem* parent, const Section& section, const QList<ExplorerEntry>& entries);
    void decorate(QTreeWidgetItem* item);  // its look, with the editor's state, and its children's
    void applyFilter();
    void reveal(const QString& key);       // the row of a tab's session key selected and scrolled to
    void rewatch();
    void showMenu(const QPoint& at);
    void startRename(const QString& entryId);
    Section* sectionOf(const QTreeWidgetItem* item);
    EditorState resolveProject(EditorState editor);
    ExplorerEntry sourceEntry(const QTreeWidgetItem* item) const;  // as its section made it
    QList<ExplorerAction> actionsOf(const QTreeWidgetItem* item);  // what its section offers for it

    QList<Section> sections_;
    ExplorerOperations& operations_;
    QString name_;
    QLabel* title_ = nullptr;
    QList<QPair<ExplorerAction, QToolButton*>> buttons_;  // the header's, by what they do
    QLineEdit* filter_ = nullptr;
    QStackedWidget* pages_ = nullptr;  // the tree, or the offers
    QListWidget* suggestions_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QFileSystemWatcher watcher_;
    QTimer settle_;
    EditorState editor_;
    QString lastProjectConf_;
};
