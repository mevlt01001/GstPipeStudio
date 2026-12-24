// livepane.cc – see livepane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/livepane.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRectF>
#include <QResizeEvent>
#include <QShowEvent>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/standing/standing.h"
#include "doc/trend/trend.h"
#include "engine/explain/explain.h"
#include "qtui/icons.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"
#include "ui/chart/chart.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

constexpr int kRow = 25;
constexpr int kNumberWidth = 92;  // one of numbers, at least: "Works for"
constexpr int kNameWidth = 110;   // the names, at least,
constexpr int kNamesMost = 240;   // and at most: longer ones are shortened
constexpr int kNameRound = 44;    // a name's dot, and the room round both
constexpr int kChartLeast = 260;  // the chart, at least
constexpr int kChartsRoom = 760;  // narrower: only the table
constexpr int kScrollBar = 10;    // beside the numbers
constexpr double kDot = 7;

QIcon Dot(const QColor& color) {
  constexpr int kSide = 12;
  constexpr int kSharp = 3;  // on any screen
  QPixmap dot(kSide * kSharp, kSide * kSharp);
  dot.setDevicePixelRatio(kSharp);
  dot.fill(Qt::transparent);
  QPainter p(&dot);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawEllipse(QRectF((kSide - kDot) / 2, (kSide - kDot) / 2, kDot, kDot));
  return QIcon(dot);
}

}  // namespace

class LivePane::Box : public QFrame {
 public:
  explicit Box(std::function<void()> help)
      : what_(new QLabel), help_(new QLabel), way_(new QPushButton) {
    what_->setObjectName("SideTitle");
    auto* text = new QVBoxLayout;
    text->setSpacing(1);
    for (QLabel* l : {what_, help_}) {
      l->setTextFormat(Qt::PlainText);
      l->setWordWrap(true);
      l->setTextInteractionFlags(Qt::TextSelectableByMouse);
      text->addWidget(l);
    }
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(kTextLeft, 10, 14, 11);
    layout->setSpacing(14);
    layout->addLayout(text, 1);
    layout->addWidget(way_, 0, Qt::AlignVCenter);
    connect(way_, &QPushButton::clicked, this, std::move(help));
  }
  void Tell(const std::optional<engine::Explanation>& e,
            const std::string& way) {
    using Kind = engine::Explanation::Kind;
    setVisible(e.has_value());
    if (!e) return;
    const bool trouble = e->kind == Kind::kTrouble;
    tone_ = trouble                  ? doc::Tone::kWarning
            : e->kind == Kind::kFine ? doc::Tone::kGood
                                     : doc::Tone::kLive;
    setObjectName(trouble ? "Trouble" : "Goes");
    style()->unpolish(this);
    style()->polish(this);
    what_->setText(Q(e->what));
    help_->setText(Q(e->help));
    help_->setVisible(!e->help.empty());
    way_->setText(Q(way));
    way_->setVisible(!way.empty());
  }

 protected:
  void paintEvent(QPaintEvent* event) override {
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (const auto look = LookOf(tone_)) {
      DrawIcon(p, look->icon, QRectF(14, 10, 20, 20), qtui::ColorOf(look->ink));
    }
  }

 private:
  static constexpr int kTextLeft = 44;
  doc::Tone tone_ = doc::Tone::kGood;
  QLabel* what_;
  QLabel* help_;
  QPushButton* way_;
};

LivePane::LivePane(QWidget* parent)
    : QWidget(parent),
      box_(new Box([this] { emit WayWanted(); })),
      none_(new QLabel("Press Run: how fast each element works, and which one "
                       "holds the others up, is told here.")),
      table_(new QTableWidget),
      chart_(new Chart) {
  QStringList titles{"Element"};
  for (const doc::Metric m : doc::AllMetrics()) {
    columns_.push_back(m);
    titles << Q(doc::TitleOf(m));
  }
  table_->setColumnCount(static_cast<int>(titles.size()));
  table_->setHorizontalHeaderLabels(titles);
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    auto* head = table_->horizontalHeaderItem(static_cast<int>(i) + 1);
    head->setToolTip(Q(doc::WhatOf(columns_[i])) +
                     "\nClick to see it over time.");
    head->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
  }
  table_->horizontalHeaderItem(0)->setTextAlignment(Qt::AlignLeft |
                                                    Qt::AlignVCenter);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setSelectionMode(QAbstractItemView::SingleSelection);
  table_->verticalHeader()->hide();
  table_->verticalHeader()->setDefaultSectionSize(kRow);
  table_->setShowGrid(false);
  table_->setIconSize({12, 12});
  QHeaderView* head = table_->horizontalHeader();
  head->setHighlightSections(false);
  head->setSectionsClickable(true);
  head->setMinimumSectionSize(kNumberWidth);
  head->setSectionResizeMode(QHeaderView::Stretch);
  head->setSectionResizeMode(0, QHeaderView::Fixed);
  connect(head, &QHeaderView::sectionClicked, this, [this](int column) {
    if (column > 0) Watch(columns_[static_cast<std::size_t>(column) - 1]);
  });
  connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
    const auto chosen = table_->selectedItems();
    Highlight(chosen.isEmpty()
                  ? ""
                  : table_->item(chosen[0]->row(), 0)->text().toStdString());
  });
  connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int row) {
    emit ElementClicked(table_->item(row, 0)->text().toStdString());
  });

  auto* numbers = new qtui::Splitter(Qt::Horizontal);
  numbers->addWidget(table_);
  numbers->addWidget(chart_);
  numbers->setStretchFactor(0, 5);
  numbers->setStretchFactor(1, 3);
  numbers->setChildrenCollapsible(false);
  numbers_ = numbers;
  none_->setObjectName("Hint");
  none_->setAlignment(Qt::AlignCenter);
  none_->setWordWrap(true);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(16, 10, 16, 6);
  layout->setSpacing(8);
  layout->addWidget(box_);
  layout->addWidget(numbers_, 1);
  layout->addWidget(none_, 1);
  box_->hide();
  Watch(watched_);
  Fill();
}

LivePane::~LivePane() = default;

void LivePane::Clear() {
  highlighted_.clear();
  Show(doc::Trend());
  Explain(std::nullopt, "");
}

void LivePane::Show(const doc::Trend& trend) {
  trend_ = trend;
  behind_ = !isVisible();
  if (!behind_) Fill();
}

void LivePane::Explain(const std::optional<engine::Explanation>& explanation,
                       const std::string& way) {
  if (explanation == explanation_ && way == way_) return;
  explanation_ = explanation;
  way_ = way;
  box_->Tell(explanation, way);
  FillTable();
}

int LivePane::rows() const { return static_cast<int>(trend_.rows().size()); }

doc::Metric LivePane::Watched() const { return watched_; }

void LivePane::Watch(doc::Metric metric) {
  watched_ = metric;
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    QTableWidgetItem* head =
        table_->horizontalHeaderItem(static_cast<int>(i) + 1);
    QFont font = qtui::UiFont(qtui::kWordsSize);
    font.setBold(columns_[i] == metric);
    head->setFont(font);
    head->setForeground(columns_[i] == metric ? qtui::Current().accent
                                              : qtui::Current().muted);
  }
  chart_->Show(trend_, watched_, highlighted_);
}

void LivePane::Highlight(const std::string& element) {
  if (element == highlighted_) return;
  highlighted_ = element;
  chart_->Show(trend_, watched_, highlighted_);
}

void LivePane::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (!qtui::IsSchemeChange(*event)) return;
  Watch(watched_);
  FillTable();
}

void LivePane::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  if (behind_) Fill();
}

void LivePane::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  chart_->setVisible(width() >= kChartsRoom);
  GiveRoom();
}

// The numbers first, the chart has what is left; but enough to be read.
void LivePane::GiveRoom() {
  int needed = table_->columnWidth(0) + kScrollBar;
  for (int i = 1; i < table_->columnCount(); ++i) {
    if (!table_->isColumnHidden(i)) needed += kNumberWidth;
  }
  table_->setMinimumWidth(std::min(needed, width() - kChartLeast));
}

void LivePane::Fill() {
  behind_ = false;
  none_->setVisible(trend_.empty());
  numbers_->setVisible(!trend_.empty());
  FillTable();
  if (chart_->isVisible()) chart_->Show(trend_, watched_, highlighted_);
}

void LivePane::FillTable() {
  const qtui::Colors& c = qtui::Current();
  const std::vector<doc::Row>& rows = trend_.rows();
  std::vector<bool> known(columns_.size(), false);
  bool others = false;  // other elements than before
  table_->setRowCount(static_cast<int>(rows.size()));
  // Only what is another than before: most of it is not, four times a second.
  const auto cell = [this](int row, int column) {
    QTableWidgetItem* item = table_->item(row, column);
    if (item == nullptr) {
      item = new QTableWidgetItem;  // the table's
      item->setTextAlignment((column == 0 ? Qt::AlignLeft : Qt::AlignRight) |
                             Qt::AlignVCenter);
      table_->setItem(row, column, item);
    }
    return item;
  };
  for (int r = 0; r < table_->rowCount(); ++r) {
    const doc::Row& row = rows[static_cast<std::size_t>(r)];
    const bool found = explanation_ && row.element == explanation_->element;
    const QBrush under = found ? QBrush(c.warning_soft) : QBrush();
    QTableWidgetItem* name = cell(r, 0);
    if (name->text() != Q(row.element)) {
      others = true;
      name->setText(Q(row.element));
      name->setIcon(Dot(qtui::SeriesColor(r)));
      name->setToolTip(Q(row.element));
    }
    if (name->background() != under) name->setBackground(under);
    for (std::size_t i = 0; i < columns_.size(); ++i) {
      QTableWidgetItem* item = cell(r, static_cast<int>(i) + 1);
      const QString text = Q(doc::Said(columns_[i], row.point.of(columns_[i])));
      if (item->text() != text) item->setText(text);
      if (item->background() != under) item->setBackground(under);
      if (!text.isEmpty()) known[i] = true;
      const bool lost = columns_[i] == doc::Metric::kDrop &&
                        row.point.of(doc::Metric::kDrop) > 0;
      const QBrush ink(lost ? c.warning : c.text);
      if (item->foreground() != ink) item->setForeground(ink);
    }
  }
  if (others) {
    int wide = kNameWidth;
    for (const doc::Row& row : rows) {
      wide = std::max(
          wide,
          table_->fontMetrics().horizontalAdvance(Q(row.element)) + kNameRound);
    }
    table_->setColumnWidth(0, std::min(wide, kNamesMost));
  }
  // A column no element knows says nothing: left out while it is so.
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    const int column = static_cast<int>(i) + 1;
    const bool hide = !rows.empty() && !known[i];
    if (table_->isColumnHidden(column) != hide) {
      table_->setColumnHidden(column, hide);
      others = true;
    }
  }
  if (others) GiveRoom();
}

}  // namespace gps::ui
