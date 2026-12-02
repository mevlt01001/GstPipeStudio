// explorer.cpp – see explorer.h.
#include "explorer.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <functional>

#include "explorerlook.h"
#include "explorersource.h"
#include "fileoperations.h"
#include "icons.h"
#include "savetarget.h"
#include "theme.h"

using Kind = ExplorerEntry::Kind;

namespace {

constexpr int kEntry = Qt::UserRole;  // the row's entry as its section made it, without its children

ExplorerEntry stored(const QModelIndex& index) { return index.data(kEntry).value<ExplorerEntry>(); }

// Every row below item, depth first.
void forEach(QTreeWidgetItem* item, const std::function<void(QTreeWidgetItem*)>& visit) {
    for (int i = 0; i < item->childCount(); ++i) {
        visit(item->child(i));
        forEach(item->child(i), visit);
    }
}

// F2: the name in place. Each keystroke is checked (FileOperations::nameError) and the reason shown; Enter does not
// take a refused name, and the rename itself runs once the editor has closed, since it rebuilds the rows.
class RenameDelegate : public QStyledItemDelegate {
public:
    RenameDelegate(FileOperations& operations, QObject* parent) : QStyledItemDelegate(parent), operations_(operations) {}

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        auto* line = new QLineEdit(parent);
        line->setObjectName("explorerRenameEditor");
        const ExplorerEntry entry = stored(index);
        connect(line, &QLineEdit::textEdited, line, [this, line, entry] { show(line, operations_.nameError(entry, line->text())); });
        return line;
    }

    // The name without its ending is selected (once the view has selected all of it): typing keeps .conf.
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        auto* line = static_cast<QLineEdit*>(editor);
        const ExplorerEntry entry = stored(index);
        line->setText(entry.name);
        const int dot = entry.onDisk() ? entry.name.lastIndexOf('.') : -1;
        QTimer::singleShot(0, line, [line, length = dot > 0 ? dot : entry.name.size()] { line->setSelection(0, length); });
    }

    void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override {
        const QString wanted = static_cast<QLineEdit*>(editor)->text();
        const ExplorerEntry entry = stored(index);
        if (wanted == entry.name || !operations_.nameError(entry, wanted).isEmpty()) return;
        QTimer::singleShot(0, &operations_, [operations = &operations_, entry, wanted] { operations->rename(entry, wanted); });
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

    FileOperations& operations_;
};

}  // namespace

Explorer::Explorer(const QString& name, const QList<ExplorerSource*>& sections, FileOperations& operations, QWidget* parent)
    : QWidget(parent), operations_(operations), name_(name) {
    setObjectName("explorer");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    tree_ = new QTreeWidget(this);
    tree_->setObjectName("explorerTree");
    tree_->setHeaderHidden(true);
    tree_->setFrameShape(QFrame::NoFrame);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    tree_->setEditTriggers(QAbstractItemView::EditKeyPressed);
    tree_->setItemDelegate(new RenameDelegate(operations, tree_));
    tree_->installEventFilter(this);
    for (ExplorerSource* source : sections) {
        auto* header = new QTreeWidgetItem(tree_);
        header->setFlags(Qt::ItemIsEnabled);
        header->setExpanded(true);
        sections_.append({source, header, {}, {}, {}});
        connect(source, &ExplorerSource::changed, &settle_, qOverload<>(&QTimer::start));
    }
    // One section: the tree is its rows, its header is the view's.
    if (sections_.size() == 1) tree_->setRootIndex(tree_->model()->index(0, 0));

    layout->addWidget(makeHeader());
    filter_ = new QLineEdit(this);
    filter_->setObjectName("explorerFilter");
    filter_->setPlaceholderText("Filter");
    filter_->setClearButtonEnabled(true);
    connect(filter_, &QLineEdit::textChanged, this, &Explorer::applyFilter);
    auto* filterRow = new QHBoxLayout;
    filterRow->setContentsMargins(8, 2, 8, 6);
    filterRow->addWidget(filter_);
    layout->addLayout(filterRow);
    pages_ = new QStackedWidget(this);
    pages_->addWidget(tree_);
    pages_->addWidget(makeIdlePage());
    layout->addWidget(pages_, 1);
    Theme::onChanged(this, [this] {
        for (const auto& section : sections_) decorate(section.header);
        showHeader();
    });

    settle_.setSingleShot(true);
    settle_.setInterval(kSettleMs);
    connect(&settle_, &QTimer::timeout, this, &Explorer::refresh);
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, &settle_, qOverload<>(&QTimer::start));
    connect(&operations, &FileOperations::wrote, &settle_, qOverload<>(&QTimer::start));
    connect(tree_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
        const QList<ExplorerAction> offered = actionsOf(item);
        if (offered.contains(ExplorerAction::AddComponent)) operations_.run(ExplorerAction::AddComponent, entryOf(item));
        else if (offered.contains(ExplorerAction::Open) || offered.contains(ExplorerAction::Edit)) operations_.open(entryOf(item));
    });
    connect(tree_, &QWidget::customContextMenuRequested, this, &Explorer::showMenu);
    connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) { sectionOf(item)->expanded.insert(sourceEntry(item).id()); });
    connect(tree_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) { sectionOf(item)->expanded.remove(sourceEntry(item).id()); });
    refresh();
}

// The view's name, or its one section's, and the section's buttons; Collapse all shuts every folder.
QWidget* Explorer::makeHeader() {
    auto* bar = new QWidget(this);
    bar->setObjectName("explorerHeader");
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(12, 6, 6, 4);
    row->setSpacing(2);
    title_ = new QLabel(bar);
    title_->setObjectName("explorerTitle");
    QFont font = title_->font();
    font.setPointSizeF(font.pointSizeF() * 0.85);
    font.setBold(true);
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
    title_->setFont(font);
    title_->setMinimumWidth(0);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // a long project name is cut, not the panel widened
    row->addWidget(title_, 1);
    auto button = [&](const QString& objectName) {
        auto* b = new QToolButton(bar);
        b->setObjectName(objectName);
        b->setAutoRaise(true);
        b->setFixedSize(24, 24);
        b->setIconSize(QSize(15, 15));
        row->addWidget(b);
        return b;
    };
    if (sections_.size() == 1) {
        ExplorerSource* source = sections_.first().source;
        for (const ExplorerAction a : source->quickActions()) {
            QToolButton* b = button(ExplorerLook::actionName(a) + "Button");
            buttons_.append({a, b});
            connect(b, &QToolButton::clicked, this, [this, a, source] { act(a, source->header(editor_), source); });
        }
    }
    QToolButton* collapse = button("explorerCollapseButton");
    collapse->setToolTip("Collapse all folders");
    connect(collapse, &QToolButton::clicked, this, [this] {
        for (Section& s : sections_) {
            forEach(s.header, [](QTreeWidgetItem* item) { item->setExpanded(false); });
            s.expanded.clear();
        }
    });
    return bar;
}

// While its one section has nothing open: what it says, what it offers and what it knows (the projects to open).
QWidget* Explorer::makeIdlePage() {
    auto* page = new QWidget(this);
    page->setObjectName("explorerIdle");
    auto* col = new QVBoxLayout(page);
    col->setContentsMargins(14, 8, 14, 12);
    col->setSpacing(8);
    auto* text = new QLabel("No project is open. Open a project folder to see its pipelines and templates.", page);
    text->setObjectName("explorerIdleText");
    text->setWordWrap(true);
    col->addWidget(text);
    if (sections_.size() == 1) {
        ExplorerSource* source = sections_.first().source;
        bool first = true;
        for (const ExplorerAction a : source->idleActions()) {
            auto* b = new QPushButton(ExplorerLook::actionText(a, {}), page);
            b->setObjectName(ExplorerLook::actionName(a) + "Offer");
            if (first) b->setProperty("accent", true);
            first = false;
            connect(b, &QPushButton::clicked, this, [this, a, source] { act(a, source->header(editor_), source); });
            col->addWidget(b);
        }
    }
    auto* known = new QLabel("PROJECTS", page);
    known->setObjectName("explorerIdleHeading");
    col->addSpacing(6);
    col->addWidget(known);
    suggestions_ = new QListWidget(page);
    suggestions_->setObjectName("explorerSuggestions");
    suggestions_->setFrameShape(QFrame::NoFrame);
    connect(suggestions_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        operations_.open(item->data(kEntry).value<ExplorerEntry>());
    });
    connect(suggestions_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        operations_.open(item->data(kEntry).value<ExplorerEntry>());
    });
    col->addWidget(suggestions_, 1);
    return page;
}

bool Explorer::idle() const { return sections_.size() == 1 && sections_.first().source->idle(editor_); }

void Explorer::showHeader() {
    const bool nothingOpen = idle();
    pages_->setCurrentIndex(nothingOpen ? 1 : 0);
    filter_->setVisible(!nothingOpen);
    const ExplorerEntry head = sections_.size() == 1 ? sections_.first().source->header(editor_) : ExplorerEntry{};
    title_->setText((sections_.size() == 1 ? head.name : name_).toUpper());
    title_->setToolTip(head.detail);
    for (const auto& [action, b] : std::as_const(buttons_)) {
        const Icons::Name icon = action == ExplorerAction::NewPipeline ? Icons::Name::NewPipeline
                                 : action == ExplorerAction::NewFolder ? Icons::Name::NewFolder
                                 : action == ExplorerAction::Refresh   ? Icons::Name::Refresh
                                                                       : Icons::Name::Plus;
        b->setIcon(Icons::icon(icon, Theme::muted(), 15));
        b->setToolTip(ExplorerLook::actionText(action, head));
        const bool needsFolder = action == ExplorerAction::NewPipeline || action == ExplorerAction::NewFolder;
        b->setVisible(!nothingOpen || !needsFolder);
    }
    if (auto* collapse = findChild<QToolButton*>("explorerCollapseButton")) {
        collapse->setIcon(Icons::icon(Icons::Name::CollapseAll, Theme::muted(), 15));
        collapse->setVisible(!nothingOpen);
    }
    if (nothingOpen) {
        suggestions_->clear();
        for (const ExplorerEntry& e : sections_.first().source->suggestions(editor_)) {
            auto* item = new QListWidgetItem(Icons::folder(Theme::muted(), 15), e.name, suggestions_);
            item->setToolTip(e.detail);
            item->setData(kEntry, QVariant::fromValue(e));
        }
        if (auto* heading = findChild<QLabel*>("explorerIdleHeading")) heading->setVisible(suggestions_->count() > 0);
    }
}

void Explorer::act(ExplorerAction action, const ExplorerEntry& entry, ExplorerSource* source) {
    if (action == ExplorerAction::Refresh) reread(source);
    else if (action == ExplorerAction::Rename) startRename(entry.id());
    else operations_.run(action, entry);
}

void Explorer::reread(ExplorerSource* source) {
    source->refresh();
    refresh();
}

void Explorer::present(const EditorState& editor) {
    if (editor == editor_) return;  // the window tells after every change; most change nothing here
    const bool context = editor.projectConf != editor_.projectConf || editor.openFiles() != editor_.openFiles();
    const bool moved = editor.front != editor_.front;
    editor_ = editor;
    if (context) refresh();
    for (const Section& s : std::as_const(sections_)) decorate(s.header);
    showHeader();
    if (moved || context) reveal(editor_.front);
}

void Explorer::refresh() {
    for (Section& s : sections_) reload(s);
    rewatch();
    showHeader();
}

QString Explorer::title() const { return editor_.unsaved ? QString("%1 · %2 unsaved").arg(name_).arg(editor_.unsaved) : name_; }

ExplorerEntry Explorer::sourceEntry(const QTreeWidgetItem* item) const { return item->data(0, kEntry).value<ExplorerEntry>(); }

// Decided on the row as it is drawn: an open tab's state over the disk's.
QList<ExplorerAction> Explorer::actionsOf(const QTreeWidgetItem* item) { return sectionOf(item)->source->actions(entryOf(item)); }

// The editor's state of the tab the row opens in wins over what the disk says.
ExplorerEntry Explorer::entryOf(const QTreeWidgetItem* item) const {
    ExplorerEntry e = sourceEntry(item);
    const QString key = e.key();
    if (!key.isEmpty()) {
        if (editor_.open.contains(key)) e.state = editor_.open.value(key);
        if (e.kind == Kind::Conf && editor_.validation.contains(key)) e.validation = editor_.validation.value(key);
    }
    if (e.kind == Kind::Project) {
        const QString folder = e.location();
        for (auto it = editor_.open.cbegin(); it != editor_.open.cend(); ++it) {
            if (SaveTarget::kindOf(it.key()) != ProjectConfTarget::kKind) continue;
            if (QFileInfo(SaveTarget::valueOf(it.key())).absolutePath() != folder) continue;
            if (it.value() == ExplorerEntry::State::Unsaved) e.state = ExplorerEntry::State::Unsaved;
            else if (it.value() == ExplorerEntry::State::Open && e.state == ExplorerEntry::State::Ok) e.state = ExplorerEntry::State::Open;
        }
    }
    return e;
}

QTreeWidgetItem* Explorer::itemOf(const QString& entryId) const {
    QTreeWidgetItem* found = nullptr;
    for (const Section& s : sections_) {
        forEach(s.header, [&](QTreeWidgetItem* item) {
            if (!found && sourceEntry(item).id() == entryId) found = item;
        });
    }
    return found;
}

void Explorer::reload(Section& s) {
    const ExplorerEntry head = s.source->header(editor_);
    QList<ExplorerEntry> entries = s.source->entries(editor_);
    if (entries.isEmpty()) {
        ExplorerEntry hint;
        hint.origin = s.source->id();
        hint.name = s.source->emptyHint();
        entries << hint;
    }
    if (s.built && head == s.head && entries == s.entries) return;
    const QString selected = tree_->currentItem() ? sourceEntry(tree_->currentItem()).id() : QString();
    const bool ownsSelection = tree_->currentItem() && sectionOf(tree_->currentItem()) == &s;
    s.header->setData(0, kEntry, QVariant::fromValue(head));
    qDeleteAll(s.header->takeChildren());
    fill(s.header, s, entries);
    s.head = head;
    s.entries = entries;
    s.built = true;
    decorate(s.header);
    applyFilter();
    if (ownsSelection) {
        if (QTreeWidgetItem* again = itemOf(selected)) tree_->setCurrentItem(again);
    }
}

void Explorer::applyFilter() {
    if (!filter_) return;
    const QString query = filter_->text().trimmed();
    std::function<bool(QTreeWidgetItem*, const Section&)> filterItem = [&](QTreeWidgetItem* item, const Section& sec) {
        const ExplorerEntry e = sourceEntry(item);
        bool childMatched = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (filterItem(item->child(i), sec)) childMatched = true;
        }
        if (query.isEmpty()) {
            item->setHidden(false);
            if (item != sec.header) item->setExpanded(sec.expanded.contains(e.id()));
            return true;
        }
        if (item == sec.header) {
            item->setHidden(false);
            item->setExpanded(true);
            return true;
        }
        const bool selfMatched = e.kind != Kind::Hint &&
                                 (e.name.contains(query, Qt::CaseInsensitive) || item->text(0).contains(query, Qt::CaseInsensitive) ||
                                  (e.kind == Kind::Component && e.path.contains(query, Qt::CaseInsensitive)));
        const bool visible = selfMatched || childMatched;
        item->setHidden(!visible);
        if (childMatched) item->setExpanded(true);
        return visible;
    };
    for (const Section& s : std::as_const(sections_)) filterItem(s.header, s);
}

void Explorer::fill(QTreeWidgetItem* parent, const Section& s, const QList<ExplorerEntry>& entries) {
    for (const ExplorerEntry& e : entries) {
        auto* item = new QTreeWidgetItem(parent);
        ExplorerEntry row = e;
        row.children.clear();
        item->setData(0, kEntry, QVariant::fromValue(row));
        Qt::ItemFlags flags = Qt::ItemIsEnabled;
        if (e.kind != Kind::Hint) flags |= Qt::ItemIsSelectable;
        if (s.source->actions(row).contains(ExplorerAction::Rename)) flags |= Qt::ItemIsEditable;
        item->setFlags(flags);
        fill(item, s, e.children);
        item->setExpanded(s.expanded.contains(row.id()));
    }
}

void Explorer::decorate(QTreeWidgetItem* item) {
    ExplorerLook::apply(item, entryOf(item));
    for (int i = 0; i < item->childCount(); ++i) decorate(item->child(i));
}

void Explorer::reveal(const QString& key) {
    if (key.isEmpty()) return;
    for (const Section& s : std::as_const(sections_)) {
        QTreeWidgetItem* found = nullptr;
        QTreeWidgetItem* fallback = nullptr;
        forEach(s.header, [&](QTreeWidgetItem* item) {
            const ExplorerEntry e = sourceEntry(item);
            if (e.key() != key) return;
            if (e.kind != Kind::Project && !found) found = item;
            else if (!fallback) fallback = item;
        });
        QTreeWidgetItem* target = found ? found : fallback;
        if (!target) continue;
        for (QTreeWidgetItem* up = target->parent(); up; up = up->parent()) {
            up->setExpanded(true);
            if (up->parent()) {
                if (Section* sec = sectionOf(up)) sec->expanded.insert(sourceEntry(up).id());
            }
        }
        tree_->setCurrentItem(target);
        tree_->scrollToItem(target);
        return;
    }
}

// The folders the sections show that exist now; the rest leave the watcher.
void Explorer::rewatch() {
    QStringList wanted;
    for (const Section& s : std::as_const(sections_)) {
        for (const QString& dir : s.source->watched(editor_)) {
            if (QFileInfo(dir).isDir() && !wanted.contains(dir)) wanted << dir;
        }
    }
    QStringList gone;
    for (const QString& dir : watcher_.directories()) {
        if (!wanted.contains(dir)) gone << dir;
    }
    if (!gone.isEmpty()) watcher_.removePaths(gone);
    for (const QString& dir : std::as_const(wanted)) {
        if (!watcher_.directories().contains(dir)) watcher_.addPath(dir);
    }
}

// The row's menu, or its section's on the header. Rename happens in place and Refresh here; the rest is FileOperations'.
void Explorer::showMenu(const QPoint& at) {
    QTreeWidgetItem* item = tree_->itemAt(at);
    ExplorerSource* source = item ? sectionOf(item)->source : sections_.size() == 1 ? sections_.first().source : nullptr;
    if (!source) return;
    // Below the last row: the section's own menu (New pipeline, New folder, Reveal…).
    const ExplorerEntry entry = item ? entryOf(item) : source->header(editor_);
    const QList<ExplorerAction> offered = item ? actionsOf(item) : source->actions(entry);
    operations_.popup(offered, entry, tree_->viewport()->mapToGlobal(at), [this, entry, source](ExplorerAction a) {
        if (a != ExplorerAction::Rename && a != ExplorerAction::Refresh) return false;
        act(a, entry, source);
        return true;
    });
}

void Explorer::startRename(const QString& entryId) {
    if (QTreeWidgetItem* item = itemOf(entryId)) {
        tree_->setCurrentItem(item);
        tree_->editItem(item);
    }
}

Explorer::Section* Explorer::sectionOf(const QTreeWidgetItem* item) {
    while (item->parent()) item = item->parent();
    for (Section& s : sections_) {
        if (s.header == item) return &s;
    }
    return nullptr;
}

namespace {
// The keys of the canvas commands (Delete, Cut, Copy, Paste, Duplicate, Select all): in the tree they would act on a
// canvas the user is not looking at.
bool canvasKey(const QKeyEvent* key) {
    return key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace || key->matches(QKeySequence::Cut) ||
           key->matches(QKeySequence::Copy) || key->matches(QKeySequence::Paste) || key->matches(QKeySequence::SelectAll) ||
           (key->key() == Qt::Key_D && key->modifiers() == Qt::ControlModifier);
}
}  // namespace

// The canvas commands do not see their keys while the tree has focus; Del moves the selected row to the trash.
bool Explorer::eventFilter(QObject* watched, QEvent* event) {
    const bool key = event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress;
    if (watched != tree_ || !key || !canvasKey(static_cast<QKeyEvent*>(event))) return QWidget::eventFilter(watched, event);
    event->accept();
    QTreeWidgetItem* item = tree_->currentItem();
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Delete && item &&
        actionsOf(item).contains(ExplorerAction::Delete))
        operations_.remove(entryOf(item));
    return true;
}
