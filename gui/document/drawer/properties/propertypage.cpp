// propertypage.cpp
#include "propertypage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

#include "theme.h"

PropertyPage::PropertyPage(const PropertyPageInput& input, QWidget* parent) : DrawerPage(parent), input_(input) {
    setObjectName("propertyPage");

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(2);
    auto* heading = new QLabel(fromStd(input.info.entry.factory + "  —  " + input.info.entry.longName), this);
    heading->setObjectName("heading");
    heading->setWordWrap(true);
    titleCol->addWidget(heading);
    auto* sub = new QLabel(fromStd(input.info.entry.klass + (input.info.description.empty() ? "" : "  ·  " + input.info.description)), this);
    sub->setObjectName("muted");
    sub->setWordWrap(true);
    titleCol->addWidget(sub);
    root->addLayout(titleCol);

    auto* filterBar = new QHBoxLayout;
    filterBar->setSpacing(6);
    search_ = new QLineEdit(this);
    search_->setObjectName("searchBox");
    search_->setPlaceholderText("Search properties…");
    search_->setClearButtonEnabled(true);
    filterBar->addWidget(search_, 1);

    modifiedOnly_ = new QToolButton(this);
    modifiedOnly_->setObjectName("modifiedFilterButton");
    modifiedOnly_->setText("Modified");
    modifiedOnly_->setCheckable(true);
    modifiedOnly_->setToolTip("Show only modified properties");
    filterBar->addWidget(modifiedOnly_);
    connect(modifiedOnly_, &QToolButton::toggled, this, [this] { filter(search_->text()); });

    auto* reset = new QPushButton("Reset all", this);
    reset->setObjectName("resetPropertiesButton");
    reset->setProperty("ghost", true);
    reset->setToolTip("Every property back to its factory default; Save applies the change");
    filterBar->addWidget(reset);
    connect(reset, &QPushButton::clicked, this, [this] {
        for (auto* editor : editors_) editor->resetToDefault();
    });
    root->addLayout(filterBar);

    auto* contentRow = new QHBoxLayout;
    contentRow->setSpacing(12);

    // One line per editable property: its name, then its value. A value that is not the default is marked: the name in
    // the accent colour, a ↺ beside the value. Rows are hidden, not removed, by the search box.
    auto* list = new QWidget;
    auto* rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 8, 0);
    rows->setSpacing(2);
    int shown = 0;
    for (const PropertyInfo& p : input.info.properties) {
        if (!PropertyEditor::editable(p)) continue;
        const QString name = fromStd(p.name);
        auto given = input.props.find(p.name);
        std::optional<QString> current;
        if (given != input.props.end()) current = fromStd(given->second);

        auto* row = new QWidget(list);
        row->setObjectName("row_" + name);
        auto* line = new QHBoxLayout(row);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(12);

        auto* label = new QLabel(p.deprecated ? name + "  (deprecated)" : name, row);
        label->setToolTip(fromStd(p.blurb.empty() ? p.name : p.name + ": " + p.blurb));
        label->setMinimumWidth(110);
        label->setMaximumWidth(180);

        auto* editor = new PropertyEditor(p, current, row);
        editor->setObjectName("editor_" + name);
        editor->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto mark = [label, editor, deprecated = p.deprecated] {
            Theme::setStyle(label, deprecated ? "color: @muted@;" :
                           editor->isDefault() ? QString() : "color: @accent@; font-weight: bold;");
        };
        mark();
        connect(editor, &PropertyEditor::edited, label, mark);

        line->addWidget(label, 0, Qt::AlignVCenter | Qt::AlignLeft);
        line->addWidget(editor, 1, Qt::AlignVCenter | Qt::AlignLeft);
        rows->addWidget(row);
        editors_ << editor;
        rows_[name] = row;
        ++shown;
    }
    if (shown == 0) {
        auto* none = new QLabel("This element has no editable properties.", list);
        none->setObjectName("muted");
        rows->addWidget(none);
    }
    rows->addStretch(1);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setWidget(list);
    contentRow->addWidget(scroll, 3);

    auto* sideCol = new QVBoxLayout;
    sideCol->setSpacing(6);
    bool hasSide = false;

    // Request pads, src and sink alike: how many to ask for before the run; never fewer than the linked ones.
    auto requestCounts = [&](const QString& title, const std::vector<PadTemplateInfo>& templates, const std::string& prefix,
                             const std::map<std::string, int>& linked, const std::map<std::string, int>& start,
                             QMap<QString, QSpinBox*>& spins, bool patternOnly = false) {
        auto* group = new QGroupBox(title, this);
        auto* form = new QVBoxLayout(group);
        auto countOf = [](const std::map<std::string, int>& counts, const std::string& name) {
            auto found = counts.find(name);
            return found == counts.end() ? 0 : found->second;
        };
        for (const PadTemplateInfo& t : templates) {
            if (!t.isRequest() || (patternOnly && !gps::isTemplateName(t.name))) continue;
            auto* line = new QHBoxLayout;
            line->addWidget(new QLabel(fromStd(t.name), group));
            auto* spin = new QSpinBox(group);
            spin->setObjectName(fromStd(prefix + t.name));
            spin->setRange(countOf(linked, t.name), 32);
            spin->setValue(countOf(start, t.name));
            line->addWidget(spin);
            line->addStretch(1);
            form->addLayout(line);
            spins[fromStd(t.name)] = spin;
        }
        if (form->isEmpty()) {
            delete group;
            return;
        }
        sideCol->addWidget(group);
        hasSide = true;
    };
    requestCounts("Request src pads", input.info.srcTemplates(), "padCount_", input.linkedSrc, input.requestSrc, pads_);
    requestCounts("Request sink pads", input.info.sinkTemplates(), "sinkPadCount_", input.linkedSink, input.requestSink, sinkPadsCount_, true);

    if (input.sinkPads.size() > 1) {
        auto* group = new QGroupBox("Connect to sink pad", this);
        auto* form = new QVBoxLayout(group);
        sinkPads_ = new QComboBox(group);
        sinkPads_->setObjectName("sinkPadCombo");
        sinkPads_->addItems(input.sinkPads);
        form->addWidget(sinkPads_);
        sideCol->addWidget(group);
        hasSide = true;
    }
    if (hasSide) {
        sideCol->addStretch(1);
        contentRow->addLayout(sideCol, 1);
    } else {
        delete sideCol;
    }
    root->addLayout(contentRow, 1);

    QHBoxLayout* buttons = addFooter(root, input.acceptText);
    if (input.canDelete) {
        auto* del = new QPushButton("Delete", this);
        del->setObjectName("deleteElementButton");
        Theme::setStyle(del, "QPushButton { background: @danger@; border-color: @error@; color: @error@; font-weight: bold; }"
                             "QPushButton:hover { background: @error@; color: @dangerText@; }");
        buttons->insertWidget(0, del);
        connect(del, &QPushButton::clicked, this, &PropertyPage::deleteRequested);
    }
    connect(primary_, &QPushButton::clicked, this, &PropertyPage::confirmed);

    connect(search_, &QLineEdit::textChanged, this, &PropertyPage::filter);
}

void PropertyPage::focusFirst() { search_->setFocus(); }

void PropertyPage::focusSearch() {
    search_->setFocus();
    search_->selectAll();
}

QString PropertyPage::sinkPad() const { return sinkPads_ ? sinkPads_->currentText() : QString(); }

void PropertyPage::filter(const QString& text) {
    const bool onlyMod = modifiedOnly_ && modifiedOnly_->isChecked();
    int idx = 0;
    for (const PropertyInfo& p : input_.info.properties) {
        if (!PropertyEditor::editable(p)) continue;
        QWidget* row = rows_.value(fromStd(p.name));
        PropertyEditor* editor = idx < editors_.size() ? editors_[idx] : nullptr;
        ++idx;
        if (!row) continue;
        const bool textMatch = text.isEmpty() || fromStd(p.name).contains(text, Qt::CaseInsensitive) ||
                               fromStd(p.nick).contains(text, Qt::CaseInsensitive) || fromStd(p.blurb).contains(text, Qt::CaseInsensitive);
        const bool modMatch = !onlyMod || (editor && !editor->isDefault());
        row->setVisible(textMatch && modMatch);
    }
}

ElementEdit PropertyPage::edit() const {
    ElementEdit e;
    e.props = PropertyEditor::collect(editors_, input_.props);
    auto counts = [](const QMap<QString, QSpinBox*>& spins, std::map<std::string, int>& out) {
        for (auto it = spins.begin(); it != spins.end(); ++it) {
            if (it.value()->value() > 0) out[toStd(it.key())] = it.value()->value();
        }
    };
    counts(pads_, e.requestSrc);
    counts(sinkPadsCount_, e.requestSink);
    return e;
}
