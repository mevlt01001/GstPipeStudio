// elementlist.cc – see elementlist.h.
// SPDX-License-Identifier: MIT
#include "ui/elementlist/elementlist.h"

#include <string>
#include <string_view>
#include <vector>

#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLocale>
#include <QMimeData>
#include <QObject>
#include <QPoint>
#include <QScrollBar>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "model/factoryfilter/factoryfilter.h"
#include "model/kind/kind.h"
#include "model/stock/stock.h"
#include "qtui/dragged.h"
#include "qtui/icons.h"
#include "qtui/rows.h"
#include "qtui/searchfield.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr int kNameRole = Qt::UserRole;          // the factory or template
constexpr int kTemplateRole = Qt::UserRole + 1;  // true: a template

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

qtui::Dragged Of(const QListWidgetItem& item) {
  return {item.data(kNameRole).toString().toStdString(),
          item.data(kTemplateRole).toBool()};
}

// The list, a row of which can be dragged onto the canvas.
class DragList : public QListWidget {
 public:
  DragList() {
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
  }

 protected:
  QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
    return items.empty() ? nullptr : qtui::ToMime(Of(*items.front()));
  }
};

template <typename Value>
QComboBox* Choices(const std::vector<model::Choice<Value>>& choices) {
  auto* box = new QComboBox;
  for (const auto& c : choices) {
    box->addItem(Q(c.label));
    box->setItemData(box->count() - 1, Q(c.what), Qt::ToolTipRole);
  }
  return box;
}

}  // namespace

ElementList::ElementList(QWidget* parent)
    : QWidget(parent),
      search_(new qtui::SearchField("Search")),
      choices_(new QToolButton),
      panel_(new QWidget),
      role_(Choices(model::RoleChoices())),
      pads_(Choices(model::PadsChoices())),
      domain_(Choices(model::DomainChoices())),
      found_(new QLabel),
      list_(new DragList) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  auto* top = new QVBoxLayout;
  top->setContentsMargins(12, 0, 12, 6);
  top->setSpacing(8);
  choices_->setObjectName("Choices");
  choices_->setProperty("class", "FieldButton");
  choices_->setIcon(qtui::IconOf(qtui::Icon::kChoices, qtui::Ink::kMuted));
  choices_->setCheckable(true);
  choices_->setToolTip("Only sources, only sound, only DeepStream …");
  choices_->setAccessibleName("Choose what is listed");
  search_->AddAtEnd(choices_);
  search_->Line().installEventFilter(this);
  top->addWidget(search_);

  panel_->setObjectName("FilterPanel");
  auto* form = new QFormLayout(panel_);
  form->setContentsMargins(2, 0, 0, 0);
  form->setVerticalSpacing(6);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  role_->setObjectName("FilterRole");
  pads_->setObjectName("FilterPads");
  domain_->setObjectName("FilterDomain");
  form->addRow("Role", role_);
  form->addRow("Pads", pads_);
  form->addRow("Domain", domain_);
  panel_->hide();
  top->addWidget(panel_);
  found_->setObjectName("Muted");
  found_->setContentsMargins(2, 0, 0, 0);
  found_->setWordWrap(true);
  found_->hide();
  top->addWidget(found_);
  layout->addLayout(top);
  qtui::UseRows(*list_);
  layout->addWidget(list_, 1);

  connect(choices_, &QToolButton::toggled, panel_, &QWidget::setVisible);
  for (QComboBox* box : {role_, pads_, domain_}) {
    connect(box, &QComboBox::currentIndexChanged, this, [this] { Fill(); });
  }
  connect(found_, &QLabel::linkActivated, this, [this] {
    Choose(model::RoleChoice::kAny, model::PadsChoice::kAny,
           model::DomainChoice::kAny);
  });
  connect(&search_->Line(), &QLineEdit::textChanged, this, [this] { Fill(); });
  connect(&search_->Line(), &QLineEdit::returnPressed, this, [this] {
    for (int i = 0; i < list_->count(); ++i) {  // the first, the best
      if (qtui::IsHead(*list_->item(i))) continue;
      Take(list_->item(i));
      return;
    }
  });
  connect(list_, &QListWidget::itemClicked, this,
          [this](QListWidgetItem* item) { Press(item); });
  connect(list_, &QListWidget::itemActivated, this,
          [this](const QListWidgetItem* item) {
            if (!qtui::IsHead(*item)) Take(item);
          });
  list_->installEventFilter(this);
  list_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(list_, &QListWidget::customContextMenuRequested, this,
          [this](const QPoint& at) {
            const QListWidgetItem* item = list_->itemAt(at);
            if (item == nullptr || !Of(*item).is_template) return;
            emit TemplateMenuWanted(Of(*item).name,
                                    list_->viewport()->mapToGlobal(at));
          });
}

ElementList::~ElementList() = default;

void ElementList::Show(const model::Stock& stock) {
  stock_ = stock;
  search_->Line().setPlaceholderText(
      stock_.size() == 0
          ? "Search"
          : "Search all " +
                QLocale(QLocale::English)
                    .toString(static_cast<qulonglong>(stock_.size())));
  Fill();
}

int ElementList::shown() const {
  int count = 0;
  for (int i = 0; i < list_->count(); ++i) {
    if (!qtui::IsHead(*list_->item(i))) ++count;
  }
  return count;
}

void ElementList::Choose(model::RoleChoice role, model::PadsChoice pads,
                         model::DomainChoice domain) {
  role_->setCurrentIndex(static_cast<int>(role));
  pads_->setCurrentIndex(static_cast<int>(pads));
  domain_->setCurrentIndex(static_cast<int>(domain));
}

// Down goes on from the search into what it found; on a head, Enter and Space
// are a press.
bool ElementList::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() != QEvent::KeyPress) {
    return QWidget::eventFilter(watched, event);
  }
  const int key = static_cast<QKeyEvent*>(event)->key();
  if (watched == list_) {
    QListWidgetItem* item = list_->currentItem();
    if (item != nullptr && qtui::IsHead(*item) &&
        (key == Qt::Key_Return || key == Qt::Key_Enter ||
         key == Qt::Key_Space)) {
      Press(item);
      return true;
    }
  } else if (key == Qt::Key_Down && list_->count() > 0) {
    list_->setFocus();
    list_->setCurrentRow(0);
    return true;
  }
  return QWidget::eventFilter(watched, event);
}

model::FactoryFilter ElementList::Chosen() const {
  model::FactoryFilter f;
  f.text = search_->Line().text().trimmed().toStdString();
  f.role = model::RoleChoices()[role_->currentIndex()].value;
  f.pads = model::PadsChoices()[pads_->currentIndex()].value;
  f.domain = model::DomainChoices()[domain_->currentIndex()].value;
  return f;
}

void ElementList::Fill() {
  const model::FactoryFilter chosen = Chosen();
  const int at = list_->verticalScrollBar()->value();
  list_->setUpdatesEnabled(false);
  list_->clear();
  if (chosen.Any()) {
    for (const model::StockItem& item : stock_.Found(chosen)) Add(item);
  } else {
    for (const model::StockGroup& group : stock_.groups()) {
      const bool open = turned_.contains(group.title) == group.all;
      list_->addItem(qtui::MakeHead(Q(group.title), open));  // the list's
      if (!open) continue;
      for (const model::StockItem& item : group.items) Add(item);
    }
    list_->doItemsLayout();
    list_->verticalScrollBar()->setValue(at);
  }
  list_->setUpdatesEnabled(true);

  model::FactoryFilter text_only;
  text_only.text = chosen.text;
  const bool narrowed = !(chosen == text_only);
  choices_->setIcon(qtui::IconOf(
      qtui::Icon::kChoices, narrowed ? qtui::Ink::kAccent : qtui::Ink::kMuted));
  const int count = shown();
  QString said = count == 0 ? "Nothing like that. Try another word."
                            : QString("%1 found").arg(count);
  if (narrowed) said += " <a href=\"all\">Show all kinds</a>";
  found_->setText(said);
  found_->setVisible(chosen.Any());
}

void ElementList::Add(const model::StockItem& item) {
  const Look look = LookOf(item.kind);
  auto* row = qtui::MakeRow(
      {Q(item.name), Q(item.words), look.icon, look.ink, item.nvidia});
  row->setData(kNameRole, Q(item.name));
  row->setData(kTemplateRole, item.kind == model::Kind::kTemplate);
  row->setToolTip(Q(item.name + "\n" + item.words +
                    (item.more.empty() ? "" : "\n" + item.more) +
                    (item.nvidia ? "\nNVIDIA" : "") +
                    "\n\nDrag it onto the canvas, or double-click" +
                    (item.kind == model::Kind::kTemplate
                         ? "\nRight-click to rename, copy or remove it"
                         : "")));
  list_->addItem(row);  // the list owns it
}

void ElementList::Press(QListWidgetItem* item) {
  if (!qtui::IsHead(*item)) return;
  const std::string title = item->text().toStdString();
  const int row = list_->row(item);
  if (turned_.erase(title) == 0) turned_.insert(title);
  Fill();
  list_->setCurrentRow(row);
}

void ElementList::Take(const QListWidgetItem* item) {
  const qtui::Dragged what = Of(*item);
  if (what.is_template) {
    emit TemplateAdded(what.name);
  } else {
    emit FactoryAdded(what.name);
  }
}

}  // namespace gps::ui
