// metricspane.cc – see metricspane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/metricspane.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/trend/trend.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

constexpr int kAll = 0;  // the element choice that draws every element

// Lines of one number, the newest on the right; a run's whole kept time wide.
class Chart : public QWidget {
 public:
  Chart() { setMinimumHeight(140); }
  std::map<std::string, std::vector<double>> series;
  std::string empty_text = "No samples yet: press Run";

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    const qtui::Colors& c = qtui::Current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setFont(qtui::UiFont(9));
    const QRectF area = QRectF(rect()).adjusted(55, 12, -12, -36);
    p.setPen(c.line);
    p.drawRect(area);
    double top = 0;
    bool any = false;  // a number that is known
    for (const auto& [name, points] : series) {
      for (double v : points) {
        if (v < 0 || !std::isfinite(v)) continue;
        any = true;
        top = std::max(top, v);
      }
    }
    if (!any) {
      p.setPen(c.muted);
      p.drawText(area, Qt::AlignCenter, Q(empty_text));
      return;
    }
    if (top <= 0) top = 1;
    p.setPen(c.muted);
    p.drawText(QRectF(0, area.top() - 6, 50, 14), Qt::AlignRight,
               Q(doc::Number(top)));
    p.drawText(QRectF(0, area.bottom() - 8, 50, 14), Qt::AlignRight, "0");
    p.drawText(area.bottomRight() + QPointF(-24, 14), "now");
    const double step =
        area.width() / static_cast<double>(doc::Trend::kKept - 1);
    int line = 0;
    for (const auto& [name, points] : series) {
      const QColor color = qtui::SeriesColor(line);
      QPainterPath path;
      bool open = false;
      const std::size_t n = points.size();
      for (std::size_t i = 0; i < n; ++i) {
        const double v = points[i];
        if (v < 0 || !std::isfinite(v)) {
          open = false;
          continue;
        }
        const QPointF at(
            area.right() - step * static_cast<double>(n - 1 - i),
            area.bottom() - std::min(v / top, 1.0) * area.height());
        if (open) {
          path.lineTo(at);
        } else {
          path.moveTo(at);
        }
        open = true;
      }
      p.setPen(QPen(color, 2));
      p.drawPath(path);
      p.setPen(color);
      p.drawText(QPointF(area.left() + 110.0 * line, height() - 6.0),
                 p.fontMetrics().elidedText(Q(name), Qt::ElideRight, 100));
      ++line;
    }
  }
};

}  // namespace

MetricsPane::MetricsPane(QWidget* parent)
    : QWidget(parent),
      element_(new QComboBox),
      metric_(new QComboBox),
      chart_(new Chart),
      table_(new QTableWidget) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  auto* controls = new QHBoxLayout;
  controls->addWidget(new QLabel("Element"));
  controls->addWidget(element_);
  controls->addWidget(new QLabel("Chart"));
  controls->addWidget(metric_);
  controls->addStretch();
  layout->addLayout(controls);
  auto* note = new QLabel(
      "Processing: from an input to the next output. Drop: of the buffers QoS "
      "messages told about. Age: how late a live source's buffers are. Queue: "
      "what a queue holds. A dash: not known.");
  note->setWordWrap(true);
  layout->addWidget(note);
  layout->addWidget(chart_, 1);
  layout->addWidget(table_, 1);

  QStringList columns{"Element"};
  for (doc::Metric m : doc::AllMetrics()) {
    columns << Q(std::string(doc::NameOf(m)));
    metric_->addItem(Q(std::string(doc::NameOf(m))));
  }
  columns << "QoS processed" << "QoS dropped";
  table_->setColumnCount(static_cast<int>(columns.size()));
  table_->setHorizontalHeaderLabels(columns);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->verticalHeader()->hide();
  table_->horizontalHeader()->setSectionResizeMode(
      QHeaderView::ResizeToContents);
  element_->addItem("All elements");

  connect(element_, &QComboBox::currentIndexChanged, this, [this] { Draw(); });
  connect(metric_, &QComboBox::currentIndexChanged, this, [this] { Draw(); });
}

MetricsPane::~MetricsPane() = default;

void MetricsPane::Clear() { Show(doc::Trend()); }

void MetricsPane::Show(const doc::Trend& trend) {
  trend_ = trend;
  // The element list grows with the run; a new run starts it anew.
  if (trend_.empty()) {
    element_->blockSignals(true);
    element_->clear();
    element_->addItem("All elements");
    element_->blockSignals(false);
  }
  for (const std::string& e : trend_.elements()) {
    if (element_->findText(Q(e)) < 0) element_->addItem(Q(e));
  }
  table_->setRowCount(static_cast<int>(trend_.rows().size()));
  int row = 0;
  for (const doc::Row& r : trend_.rows()) {
    const bool qos = r.point.of(doc::Metric::kDrop) >= 0;
    QStringList cells{Q(r.element)};
    for (doc::Metric m : doc::AllMetrics()) {
      cells << Q(doc::Number(r.point.of(m)));
    }
    cells << (qos ? QString::number(r.qos_processed) : "—")
          << (qos ? QString::number(r.qos_dropped) : "—");
    for (int col = 0; col < cells.size(); ++col) {
      table_->setItem(row, col, new QTableWidgetItem(cells[col]));
    }
    ++row;
  }
  Draw();
}

int MetricsPane::rows() const { return table_->rowCount(); }

void MetricsPane::Draw() {
  auto* chart = static_cast<Chart*>(chart_);
  chart->series.clear();
  const auto metric = doc::AllMetrics()[static_cast<std::size_t>(
      std::max(metric_->currentIndex(), 0))];
  for (const std::string& e : trend_.elements()) {
    if (element_->currentIndex() != kAll &&
        element_->currentText().toStdString() != e) {
      continue;
    }
    chart->series[e] = trend_.Series(e, metric);
  }
  chart->empty_text = trend_.empty() ? "No samples yet: press Run"
                                     : "Nothing known of this number";
  chart->update();
}

}  // namespace gps::ui
