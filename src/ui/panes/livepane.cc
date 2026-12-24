// metricspane.cc – see metricspane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/metricspane.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QEnterEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLayoutItem>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/trend/trend.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

constexpr double kWindowMs = 30000;  // the newest 30 s, as doc.trend keeps

bool Known(double v) { return v >= 0 && std::isfinite(v); }

// "−3.2 s" before now.
QString Ago(double ms) {
  if (ms < 50) return "now";
  return "−" + Q(doc::Number(ms / 1000)) + " s";
}

// "<b>Throughput</b> · buffers/s" and what it tells, for a hover.
QString Peek(doc::Metric m) {
  return "<b>" + Q(doc::TitleOf(m)) + "</b> · " + Q(doc::UnitOf(m)) + "<br>" +
         Q(doc::WhatOf(m));
}

// One number over time: a line an element, the newest on the right.
class Chart : public QWidget {
 public:
  struct Line {
    std::string element;
    int color = 0;
    std::vector<doc::Trend::Timed> points;
  };

  explicit Chart(doc::Metric metric) : metric_(metric) {
    setObjectName("Chart");
    setMinimumSize(220, 150);
    setMouseTracking(true);
    setToolTip(Peek(metric));
  }

  doc::Metric metric() const { return metric_; }
  std::vector<Line> lines;
  std::string highlighted;
  bool sampled = false;  // the run has said anything at all

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    const qtui::Colors& c = qtui::Current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(c.line);
    p.setBrush(c.panel);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    QFont title = qtui::UiFont(9);
    title.setBold(true);
    p.setFont(title);
    p.setPen(c.text);
    const QString name = Q(doc::TitleOf(metric_));
    p.drawText(QPointF(10, 18), name);
    p.setFont(qtui::UiFont(9));
    p.setPen(c.muted);
    p.drawText(QPointF(16 + QFontMetrics(title).horizontalAdvance(name), 18),
               Q(doc::UnitOf(metric_)));
    area_ = QRectF(rect()).adjusted(52, 30, -14, -24);
    if (!Domain()) {
      p.drawText(area_, Qt::AlignCenter,
                 sampled ? "Nothing known of this number for these elements"
                         : "No samples yet: press Run");
      return;
    }
    Grid(p, c);
    for (const Line& line : lines) DrawLine(p, line);
    Hover(p, c);
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    hover_x_ = event->position().x();
    update();
  }
  void leaveEvent(QEvent* /*event*/) override {
    hover_x_ = -1;
    update();
  }

 private:
  // The time and value the chart spans; false when there is nothing to draw.
  bool Domain() {
    double end = -1, first = std::numeric_limits<double>::max(), high = 0;
    bool any = false;
    for (const Line& line : lines) {
      for (const auto& at : line.points) {
        end = std::max(end, at.ms);
        first = std::min(first, at.ms);
        if (Known(at.value)) any = true;
      }
    }
    if (!any) return false;
    end_ = end;
    start_ = std::max(first, end - kWindowMs);
    span_ = std::max(end_ - start_, 1000.0);
    for (const Line& line : lines) {
      for (const auto& at : line.points) {
        if (at.ms >= start_ && Known(at.value)) high = std::max(high, at.value);
      }
    }
    top_ = doc::ScaleTop(high);
    return true;
  }

  QPointF At(double ms, double value) const {
    return {area_.right() - (end_ - ms) / span_ * area_.width(),
            area_.bottom() - std::min(value / top_, 1.0) * area_.height()};
  }

  // Lines across at round values; ticks along at round seconds.
  void Grid(QPainter& p, const qtui::Colors& c) const {
    const double mantissa = top_ / std::pow(10.0, std::floor(std::log10(top_)));
    const int across = mantissa < 1.5 || mantissa > 2.2 ? 5 : 4;
    p.setFont(qtui::UiFont(8));
    for (int i = 0; i <= across; ++i) {
      const double v = top_ * i / across;
      const double y = At(end_, v).y();
      p.setPen(QPen(i == 0 ? c.line_strong : c.line, 1,
                    i == 0 ? Qt::SolidLine : Qt::DotLine));
      p.drawLine(QPointF(area_.left(), y), QPointF(area_.right(), y));
      p.setPen(c.muted);
      p.drawText(QRectF(0, y - 7, area_.left() - 6, 14),
                 Qt::AlignRight | Qt::AlignVCenter, Q(doc::Number(v)));
    }
    double step = 1000;
    for (double s : {1000.0, 2000.0, 5000.0, 10000.0, 15000.0}) {
      step = s;
      if (span_ / s <= 6) break;
    }
    for (double ago = 0; ago <= span_ + 1; ago += step) {
      const double x = At(end_ - ago, 0).x();
      p.setPen(c.line);
      p.drawLine(QPointF(x, area_.bottom()), QPointF(x, area_.bottom() + 3));
      p.setPen(c.muted);
      p.drawText(QRectF(x - 30, area_.bottom() + 4, 60, 14), Qt::AlignCenter,
                 Ago(ago));
    }
  }

  void DrawLine(QPainter& p, const Line& line) const {
    QColor color = qtui::SeriesColor(line.color);
    const bool over = line.element == highlighted;
    if (!highlighted.empty() && !over) color.setAlpha(60);
    QPainterPath path;
    bool open = false;
    for (const auto& at : line.points) {
      if (at.ms < start_ || !Known(at.value)) {
        open = false;  // a gap: unknown then
        continue;
      }
      if (open) {
        path.lineTo(At(at.ms, at.value));
      } else {
        path.moveTo(At(at.ms, at.value));
      }
      open = true;
    }
    p.setPen(
        QPen(color, over ? 3 : 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
  }

  // Under the mouse: a line down at that time, and each element's value.
  void Hover(QPainter& p, const qtui::Colors& c) const {
    if (hover_x_ < area_.left() || hover_x_ > area_.right()) return;
    const double ms = end_ - (area_.right() - hover_x_) / area_.width() * span_;
    p.setPen(QPen(c.line_strong, 1, Qt::DashLine));
    p.drawLine(QPointF(hover_x_, area_.top()),
               QPointF(hover_x_, area_.bottom()));
    QStringList rows;
    std::vector<QColor> colors;
    double shown_ms = ms;
    for (const Line& line : lines) {
      const doc::Trend::Timed* near = nullptr;
      for (const auto& at : line.points) {
        if (at.ms < start_) continue;
        if (!near || std::abs(at.ms - ms) < std::abs(near->ms - ms)) {
          near = &at;
        }
      }
      if (!near) continue;
      shown_ms = near->ms;
      const QColor color = qtui::SeriesColor(line.color);
      if (Known(near->value)) {
        p.setPen(QPen(c.panel, 2));
        p.setBrush(color);
        p.drawEllipse(At(near->ms, near->value), 4, 4);
      }
      rows << Q(line.element) + "  " + Q(doc::Number(near->value)) +
                  (Known(near->value) ? " " + Q(doc::UnitOf(metric_)) : "");
      colors.push_back(color);
    }
    if (rows.isEmpty()) return;
    p.setFont(qtui::UiFont(8));
    const QFontMetrics fm = p.fontMetrics();
    const QString when = Ago(end_ - shown_ms);
    int wide = fm.horizontalAdvance(when);
    for (const QString& r : rows) {
      wide = std::max(wide, fm.horizontalAdvance(r));
    }
    const double w = wide + 28, h = 10 + fm.height() * (rows.size() + 1.0);
    double x = hover_x_ + 10;
    if (x + w > width() - 4.0) x = hover_x_ - 10 - w;  // flips at the side
    x = std::clamp(x, 4.0, std::max(4.0, width() - 4.0 - w));  // never out
    const QRectF box(x, area_.top() + 4, w, h);
    p.setPen(c.line);
    p.setBrush(c.raised);
    p.drawRoundedRect(box, 5, 5);
    p.setPen(c.muted);
    p.drawText(QPointF(box.left() + 8, box.top() + 4 + fm.ascent()), when);
    for (int i = 0; i < rows.size(); ++i) {
      const double y = box.top() + 4 + fm.height() * (i + 1.0);
      p.setPen(Qt::NoPen);
      p.setBrush(colors[static_cast<std::size_t>(i)]);
      p.drawEllipse(QPointF(box.left() + 12, y + fm.height() / 2.0), 3.5, 3.5);
      p.setPen(c.text);
      p.drawText(QPointF(box.left() + 20, y + fm.ascent()), rows[i]);
    }
  }

  doc::Metric metric_;
  QRectF area_;
  double start_ = 0, end_ = 0, span_ = 1, top_ = 1;
  double hover_x_ = -1;
};

// A toggle that says when the mouse is over it: an element's chip.
class Chip : public QToolButton {
 public:
  std::function<void(bool over)> hovered;

 protected:
  void enterEvent(QEnterEvent* event) override {
    if (hovered) hovered(true);
    QToolButton::enterEvent(event);
  }
  void leaveEvent(QEvent* event) override {
    if (hovered) hovered(false);
    QToolButton::leaveEvent(event);
  }
};

QIcon Dot(const QColor& color) {
  QPixmap dot(10, 10);
  dot.fill(Qt::transparent);
  QPainter p(&dot);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawEllipse(QRectF(1, 1, 8, 8));
  return QIcon(dot);
}

QToolButton* Toggle(QToolButton* b, const QString& text, const char* name) {
  b->setText(text);
  b->setObjectName(name);
  b->setCheckable(true);
  b->setChecked(true);
  b->setCursor(Qt::PointingHandCursor);
  b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  return b;
}

QLabel* Caption(const char* text) {
  auto* label = new QLabel(text);
  label->setObjectName("PaneTitle");
  return label;
}

}  // namespace

MetricsPane::MetricsPane(QWidget* parent)
    : QWidget(parent),
      watched_{doc::Metric::kOutputRate, doc::Metric::kProcessing},
      element_chips_(new QHBoxLayout),
      charts_(new QHBoxLayout),
      table_(new QTableWidget) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 6, 8, 6);
  layout->setSpacing(6);
  auto* watch = new QHBoxLayout;
  watch->setSpacing(4);
  watch->addWidget(Caption("WATCH"));
  for (doc::Metric m : doc::ChartMetrics()) {
    auto* chip = Toggle(new QToolButton, Q(doc::TitleOf(m)), "MetricChip");
    chip->setChecked(std::find(watched_.begin(), watched_.end(), m) !=
                     watched_.end());
    chip->setToolTip(Peek(m));  // what it tells, before it is chosen
    connect(chip, &QToolButton::toggled, this,
            [this, m](bool on) { Watch(m, on); });
    metric_chips_.push_back(chip);
    watch->addWidget(chip);
  }
  watch->addSpacing(16);
  watch->addWidget(Caption("ELEMENTS"));
  element_chips_->setSpacing(4);
  watch->addLayout(element_chips_);
  watch->addStretch();
  layout->addLayout(watch);

  auto* charts = new QWidget;
  charts->setLayout(charts_);
  charts_->setContentsMargins(0, 0, 0, 0);
  charts_->setSpacing(8);
  auto* split = new qtui::Splitter(Qt::Vertical);
  split->addWidget(charts);
  split->addWidget(table_);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 2);
  layout->addWidget(split, 1);

  QStringList columns{"Element"};
  for (doc::Metric m : doc::AllMetrics()) columns << Q(doc::NameOf(m));
  columns << "QoS processed" << "QoS dropped";
  table_->setColumnCount(static_cast<int>(columns.size()));
  table_->setHorizontalHeaderLabels(columns);
  int col = 1;
  for (doc::Metric m : doc::AllMetrics()) {
    table_->horizontalHeaderItem(col++)->setToolTip(Q(doc::WhatOf(m)));
  }
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->verticalHeader()->hide();
  table_->setShowGrid(false);
  table_->horizontalHeader()->setSectionResizeMode(
      QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setStretchLastSection(true);
  connect(table_, &QTableWidget::currentCellChanged, this,
          [this](int row) {  // a row chosen: its line over the others
            const QTableWidgetItem* item = table_->item(row, 0);
            Highlight(item ? item->text().toStdString() : "");
          });
  Watch(watched_.front(), true);  // the charts at first
}

MetricsPane::~MetricsPane() = default;

void MetricsPane::Clear() { Show(doc::Trend()); }

void MetricsPane::Show(const doc::Trend& trend) {
  if (trend.empty()) {  // a new run: its own elements
    while (QLayoutItem* item = element_chips_->takeAt(0)) {
      delete item->widget();
      delete item;
    }
    hidden_.clear();
    highlighted_.clear();
  }
  trend_ = trend;
  for (const std::string& e : trend_.elements()) AddElement(e);
  FillTable();
  Redraw();
}

int MetricsPane::rows() const { return table_->rowCount(); }

void MetricsPane::Watch(doc::Metric metric, bool on) {
  const auto it = std::find(watched_.begin(), watched_.end(), metric);
  if (on && it == watched_.end()) watched_.push_back(metric);
  if (!on && it != watched_.end()) watched_.erase(it);
  // In the order of the chips, the most telling first.
  std::vector<doc::Metric> ordered;
  for (doc::Metric m : doc::ChartMetrics()) {
    if (std::find(watched_.begin(), watched_.end(), m) != watched_.end()) {
      ordered.push_back(m);
    }
  }
  watched_ = ordered;
  for (QToolButton* chip : metric_chips_) {
    const bool want =
        std::find_if(watched_.begin(), watched_.end(), [chip](doc::Metric m) {
          return Q(doc::TitleOf(m)) == chip->text();
        }) != watched_.end();
    if (chip->isChecked() != want) chip->setChecked(want);
  }
  while (QLayoutItem* item = charts_->takeAt(0)) {
    delete item->widget();
    delete item;
  }
  for (doc::Metric m : watched_) charts_->addWidget(new Chart(m), 1);
  if (watched_.empty()) {
    auto* hint = new QLabel("Choose a number under WATCH to chart it");
    hint->setAlignment(Qt::AlignCenter);
    hint->setForegroundRole(QPalette::PlaceholderText);
    charts_->addWidget(hint, 1);
  }
  Redraw();
}

std::vector<doc::Metric> MetricsPane::Watched() const { return watched_; }

void MetricsPane::Draw(const std::string& element, bool on) {
  if (on) {
    hidden_.erase(element);
  } else {
    hidden_.insert(element);
  }
  for (auto* chip : findChildren<QToolButton*>("ElementChip")) {
    if (chip->text().toStdString() == element && chip->isChecked() != on) {
      chip->setChecked(on);
    }
  }
  Redraw();
}

void MetricsPane::Highlight(const std::string& element) {
  highlighted_ = element;
  Redraw();
}

void MetricsPane::AddElement(const std::string& element) {
  for (auto* chip : findChildren<QToolButton*>("ElementChip")) {
    if (chip->text().toStdString() == element) return;
  }
  const auto& all = trend_.elements();
  const int color = static_cast<int>(
      std::find(all.begin(), all.end(), element) - all.begin());
  auto* chip = new Chip;
  Toggle(chip, Q(element), "ElementChip");
  chip->setIcon(Dot(qtui::SeriesColor(color)));
  chip->setToolTip("Click to hide or show its line; hover to pick it out");
  chip->hovered = [this, element](bool over) {
    Highlight(over ? element : "");
  };
  connect(chip, &QToolButton::toggled, this,
          [this, element](bool on) { Draw(element, on); });
  element_chips_->addWidget(chip);
}

void MetricsPane::Redraw() {
  const auto& all = trend_.elements();
  for (int i = 0; i < charts_->count(); ++i) {
    auto* chart = dynamic_cast<Chart*>(charts_->itemAt(i)->widget());
    if (!chart) continue;
    chart->lines.clear();
    chart->sampled = !trend_.empty();
    chart->highlighted = hidden_.count(highlighted_) ? "" : highlighted_;
    for (std::size_t e = 0; e < all.size(); ++e) {
      if (hidden_.count(all[e])) continue;
      chart->lines.push_back({all[e], static_cast<int>(e),
                              trend_.Series(all[e], chart->metric())});
    }
    chart->update();
  }
}

void MetricsPane::FillTable() {
  const auto& rows = trend_.rows();
  table_->setRowCount(static_cast<int>(rows.size()));
  const auto metrics = doc::AllMetrics();
  std::vector<bool> known(metrics.size() + 3, false);
  known[0] = true;
  int row = 0;
  for (const doc::Row& r : rows) {
    const bool qos = Known(r.point.of(doc::Metric::kDrop));
    QStringList cells{Q(r.element)};
    for (std::size_t m = 0; m < metrics.size(); ++m) {
      const double v = r.point.of(metrics[m]);
      cells << Q(doc::Number(v));
      if (Known(v)) known[m + 1] = true;
    }
    cells << (qos ? QString::number(r.qos_processed) : "—")
          << (qos ? QString::number(r.qos_dropped) : "—");
    if (qos) known[metrics.size() + 1] = known[metrics.size() + 2] = true;
    for (int col = 0; col < cells.size(); ++col) {
      auto* item = new QTableWidgetItem(cells[col]);
      if (col > 0) item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
      table_->setItem(row, col, item);
    }
    ++row;
  }
  // A column no element knows says nothing: left out while it is so.
  for (std::size_t col = 0; col < known.size(); ++col) {
    table_->setColumnHidden(static_cast<int>(col),
                            !rows.empty() && !known[col]);
  }
}

}  // namespace gps::ui
