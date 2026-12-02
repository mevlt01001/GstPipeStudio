// pickerpage.cpp
#include "pickerpage.h"
#include "theme.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

#include "factorydelegate.h"
#include "templatepeek.h"

namespace {
constexpr int kExistingRole = Qt::UserRole + 20;  // index into PickerData::existing
constexpr int kFactoryRole = Qt::UserRole + 21;   // factory name of a new element
constexpr int kIsSourceRole = Qt::UserRole + 22;
constexpr int kIsSinkRole = Qt::UserRole + 23;
constexpr int kHasAlwaysRole = Qt::UserRole + 24;
constexpr int kHasSometimesRole = Qt::UserRole + 25;
constexpr int kHasRequestRole = Qt::UserRole + 26;
constexpr int kProviderRole = Qt::UserRole + 27;    // a component's provider (ComponentRef::provider)
constexpr int kComponentRole = Qt::UserRole + 28;   // its id there
}  // namespace

PickerPage::PickerPage(const PickerData& data, QWidget* parent) : DrawerPage(parent), data_(data) {
    setObjectName("pickerPage");

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(8);

    search_ = new QLineEdit(this);
    search_->setObjectName("searchBox");
    search_->setPlaceholderText("Search…");
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    root->addWidget(search_);

    if (data.showFilters) {
        auto makeChipGroup = [this](const QString& prefix, const QList<QPair<QString, int>>& items, auto onSelect) {
            auto* row = new QHBoxLayout;
            row->setContentsMargins(0, 0, 0, 0);
            row->setSpacing(6);
            auto* group = new QButtonGroup(this);
            group->setExclusive(true);
            for (const auto& [label, id] : items) {
                auto* btn = new QToolButton(this);
                btn->setObjectName(prefix + "_" + label.toLower());
                btn->setText(label);
                btn->setCheckable(true);
                btn->setCursor(Qt::PointingHandCursor);
                Theme::setStyle(btn,
                    "QToolButton { background: @chip@; border: 1px solid @scrollbar@; border-radius: 4px;"
                    " padding: 4px 10px; color: @chipMuted@; }"
                    "QToolButton:hover { border-color: @accent@; color: @text@; }"
                    "QToolButton:checked { background: @accent@; color: @onAccent@; border-color: @accent@; font-weight: bold; }");
                if (id == 0) btn->setChecked(true);
                group->addButton(btn, id);
                row->addWidget(btn);
            }
            row->addStretch(1);
            connect(group, &QButtonGroup::idClicked, this, onSelect);
            return row;
        };
        root->addLayout(makeChipGroup("filterRole", {{"All", RoleAll}, {"SRC", RoleSrc}, {"FILTER", RoleFilterElem}, {"SINK", RoleSink}},
                                      [this](int id) { setRoleFilter(static_cast<RoleFilter>(id)); }));
        root->addLayout(makeChipGroup("filterPresence", {{"Any Pad", PresenceAll}, {"Always", PresenceAlways}, {"Sometimes", PresenceSometimes}, {"Request", PresenceRequest}},
                                      [this](int id) { setPresenceFilter(static_cast<PresenceFilter>(id)); }));
        root->addLayout(makeChipGroup("filterDomain", {{"All Domains", DomainAll}, {"Video", DomainVideo}, {"Audio", DomainAudio}, {"Network", DomainNetwork}, {"DeepStream", DomainDeepStream}},
                                      [this](int id) { setDomainFilter(static_cast<DomainFilter>(id)); }));
    }

    list_ = new QListWidget(this);
    list_->setObjectName("pickerList");
    list_->setItemDelegate(new FactoryDelegate(list_));
    list_->setMouseTracking(true);
    list_->viewport()->installEventFilter(this);
    root->addWidget(list_, 1);
    peek_ = new QTimer(this);
    peek_->setSingleShot(true);
    peek_->setInterval(TemplatePeek::kHoverMs);
    connect(peek_, &QTimer::timeout, this, [this] {
        if (const ComponentProvider* provider = providerOf(data_.providers, peeked_.provider)) TemplatePeek::show(provider->peek(peeked_.id), QCursor::pos(), this);
    });

    auto addHeader = [&](const QString& text) {
        auto* item = new QListWidgetItem(text, list_);
        item->setData(HeaderRole, true);
        item->setFlags(Qt::NoItemFlags);
    };

    if (!data.existing.isEmpty()) {
        addHeader("Elements in the pipeline");
        for (int i = 0; i < data.existing.size(); ++i) {
            const ExistingTarget& t = data.existing[i];
            auto* item = new QListWidgetItem(t.element + " · " + t.sinkPad, list_);
            item->setData(LongNameRole, t.factory);
            item->setData(HintRole, t.request ? "Request a pad" : "");
            item->setData(SearchRole, (t.element + " " + t.factory + " " + t.sinkPad + (t.request ? " request a pad" : "")).toLower());
            item->setData(kExistingRole, i);
        }
    }

    for (const ComponentProvider* provider : data.providers) {
        QList<ComponentInfo> offered;
        for (const ComponentInfo& c : provider->components()) {
            if (!data.offers || data.offers(c)) offered << c;
        }
        if (offered.isEmpty()) continue;
        addHeader(provider->title());
        for (const ComponentInfo& c : offered) {
            auto* item = new QListWidgetItem(c.title, list_);
            item->setData(LongNameRole, c.description);
            item->setData(HintRole, c.hint);
            item->setData(SearchRole, (c.title + " " + c.ref.id + " " + c.description + " " + provider->kind()).toLower());
            item->setData(kProviderRole, c.ref.provider);
            item->setData(kComponentRole, c.ref.id);
            item->setData(kIsSourceRole, c.role == gps::Role::Source);
            item->setData(kIsSinkRole, c.role == gps::Role::Sink);
            item->setData(kHasAlwaysRole, true);
        }
    }

    // New elements: the compatible ones first in the helper's rank order, then the rest by rank and name.
    QList<FactoryEntry> ordered;
    for (const QString& name : data.compatible) {
        auto found = std::find_if(data.candidates.begin(), data.candidates.end(), [&](const FactoryEntry& e) { return fromStd(e.factory) == name; });
        if (found != data.candidates.end()) ordered << *found;
    }
    int compatibleCount = ordered.size();
    QList<FactoryEntry> rest;
    for (const FactoryEntry& e : data.candidates) {
        if (!data.compatible.contains(fromStd(e.factory))) rest << e;
    }
    std::sort(rest.begin(), rest.end(), [](const FactoryEntry& a, const FactoryEntry& b) {
        return a.rank != b.rank ? a.rank > b.rank : a.factory < b.factory;
    });
    ordered << rest;

    if (!ordered.isEmpty()) {
        addHeader(data.newHeader);
        for (int i = 0; i < ordered.size(); ++i) {
            const FactoryEntry& e = ordered[i];
            auto* item = new QListWidgetItem(fromStd(e.factory), list_);
            item->setData(LongNameRole, fromStd(e.longName));
            item->setData(NvidiaRole, e.nvidia);
            item->setData(HintRole, i < compatibleCount ? "compatible" : "");
            item->setData(SearchRole, fromStd(e.factory + " " + e.longName + " " + e.klass).toLower());
            item->setData(kFactoryRole, fromStd(e.factory));
            item->setData(kIsSourceRole, e.isSource);
            item->setData(kIsSinkRole, e.isSink);
            item->setData(kHasAlwaysRole, e.hasAlwaysSrc || e.hasAlwaysSink || (!e.hasSometimesSrc && !e.hasSometimesSink && !e.hasRequestSrc && !e.hasRequestSink));
            item->setData(kHasSometimesRole, e.hasSometimesSrc || e.hasSometimesSink);
            item->setData(kHasRequestRole, e.hasRequestSrc || e.hasRequestSink);
        }
    }

    QHBoxLayout* footer = addFooter(root, "Choose");
    connect(primary_, &QPushButton::clicked, this, [this] { choose(); });
    if (data.importComponent) {
        auto* import = new QPushButton("Import…", this);
        import->setObjectName("importTemplate");
        import->setToolTip("Import into the library");
        footer->insertWidget(0, import);
        connect(import, &QPushButton::clicked, this, data.importComponent);
    }
    if (data.componentMenu) {
        list_->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(list_, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
            const ComponentRef component = componentAt(list_->itemAt(at));
            if (!component.id.isEmpty()) data_.componentMenu(component, list_->viewport()->mapToGlobal(at));
        });
    }

    connect(search_, &QLineEdit::textChanged, this, &PickerPage::filter);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this] { choose(); });
    filter(QString());
}

void PickerPage::setRoleFilter(RoleFilter role) {
    roleFilter_ = role;
    filter(search_->text());
}

void PickerPage::setPresenceFilter(PresenceFilter presence) {
    presenceFilter_ = presence;
    filter(search_->text());
}

void PickerPage::setDomainFilter(DomainFilter domain) {
    domainFilter_ = domain;
    filter(search_->text());
}

void PickerPage::focusFirst() { search_->setFocus(); }

void PickerPage::focusSearch() {
    search_->setFocus();
    search_->selectAll();
}

void PickerPage::choose() {
    PickerChoice c = choice();
    if (c.kind != PickerChoice::None) emit picked(c);
}

void PickerPage::filter(const QString& text) {
    QString needle = text.trimmed().toLower();
    QListWidgetItem* header = nullptr;
    bool headerHasRows = false;
    QListWidgetItem* first = nullptr;
    auto closeHeader = [&] {
        if (header) header->setHidden(!headerHasRows);
    };
    for (int i = 0; i < list_->count(); ++i) {
        QListWidgetItem* item = list_->item(i);
        if (item->data(HeaderRole).toBool()) {
            closeHeader();
            header = item;
            headerHasRows = false;
            continue;
        }
        bool match = needle.isEmpty() || item->data(SearchRole).toString().contains(needle);
        if (match && (item->data(kFactoryRole).isValid() || item->data(kComponentRole).isValid())) {
            bool isSrc = item->data(kIsSourceRole).toBool();
            bool isSnk = item->data(kIsSinkRole).toBool();
            if (roleFilter_ == RoleSrc && !isSrc) match = false;
            else if (roleFilter_ == RoleFilterElem && (isSrc || isSnk)) match = false;
            else if (roleFilter_ == RoleSink && !isSnk) match = false;

            if (match && presenceFilter_ != PresenceAll && item->data(kFactoryRole).isValid()) {
                if (presenceFilter_ == PresenceAlways && !item->data(kHasAlwaysRole).toBool()) match = false;
                else if (presenceFilter_ == PresenceSometimes && !item->data(kHasSometimesRole).toBool()) match = false;
                else if (presenceFilter_ == PresenceRequest && !item->data(kHasRequestRole).toBool()) match = false;
            }
            if (match && domainFilter_ != DomainAll) {
                const QString hay = item->data(SearchRole).toString();
                if (domainFilter_ == DomainVideo && !hay.contains("video")) match = false;
                else if (domainFilter_ == DomainAudio && !hay.contains("audio")) match = false;
                else if (domainFilter_ == DomainNetwork && !hay.contains("rtp") && !hay.contains("rtsp") && !hay.contains("udp") && !hay.contains("tcp") && !hay.contains("http") && !hay.contains("network")) match = false;
                else if (domainFilter_ == DomainDeepStream && !hay.contains("nvidia") && !hay.contains("nvstream") && !hay.contains("nvinfer") && !hay.contains("nvv4l2") && !hay.contains("nvds")) match = false;
            }
        }
        item->setHidden(!match);
        if (match) {
            headerHasRows = true;
            if (!first) first = item;
        }
    }
    closeHeader();
    list_->setCurrentItem(first);  // Enter takes the best hit
}

PickerPage::~PickerPage() {
    if (TemplatePeek::current() && TemplatePeek::current()->parent() == this) TemplatePeek::hide();
}

ComponentRef PickerPage::componentAt(const QListWidgetItem* item) const {
    if (!item || !item->data(kComponentRole).isValid()) return {};
    return {item->data(kProviderRole).toString(), item->data(kComponentRole).toString()};
}


PickerChoice PickerPage::choice() const {
    PickerChoice c;
    QListWidgetItem* item = list_->currentItem();
    if (!item || item->isHidden() || item->data(HeaderRole).toBool()) return c;
    if (item->data(kExistingRole).isValid()) {
        c.kind = PickerChoice::Existing;
        c.existing = data_.existing[item->data(kExistingRole).toInt()];
    } else if (item->data(kComponentRole).isValid()) {
        c.kind = PickerChoice::Component;
        c.component = componentAt(item);
    } else {
        c.kind = PickerChoice::NewElement;
        c.factory = item->data(kFactoryRole).toString();
    }
    return c;
}

// Up and Down in the search box move the selection in the list.
bool PickerPage::eventFilter(QObject* watched, QEvent* event) {
    // A template under the pointer for a moment: a peek inside it. Moving off it, or leaving the list, hides it.
    if (watched == list_->viewport() && (event->type() == QEvent::MouseMove || event->type() == QEvent::Leave)) {
        QListWidgetItem* item = event->type() == QEvent::MouseMove ? list_->itemAt(static_cast<QMouseEvent*>(event)->position().toPoint()) : nullptr;
        const ComponentRef component = componentAt(item);
        if (!(component == peeked_)) {
            peeked_ = component;
            TemplatePeek::hide();
            if (component.id.isEmpty()) peek_->stop();
            else peek_->start();
        }
    }
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Down || key == Qt::Key_Up) {
            int step = key == Qt::Key_Down ? 1 : -1;
            for (int i = list_->currentRow() + step; i >= 0 && i < list_->count(); i += step) {
                QListWidgetItem* item = list_->item(i);
                if (!item->isHidden() && !item->data(HeaderRole).toBool()) {
                    list_->setCurrentRow(i);
                    break;
                }
            }
            return true;
        }
    }
    return DrawerPage::eventFilter(watched, event);
}
