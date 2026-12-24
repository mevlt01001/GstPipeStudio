// chart.cc – see chart.h.
// SPDX-License-Identifier: MIT
#include "ui/chart/chart.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <Qt>

#include "doc/trend/trend.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr double kWindowMs = 30000;  // the newest 30 s, as doc.trend keeps

QString Q(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

bool Known(double v) { return v >= 0 && std::isfinite(v); }

// A round step's multiples, all with as many figures as the step needs.
QString Tick(double value, double step) {
  int decimals = 0;
  for (double s = step; decimals < 6 && std::abs(s - std::round(s)) > 1e-6;
       s *= 10) {
    ++decimals;
  }
  return QString::number(value, 'f', decimals);
}

// "−3.2 s" before now.
QString Ago(double ms) {
  if (ms < 50) return "now";
  return "−" + Q(doc::Number(ms / 1000)) + " s";
}

}  // namespace

Chart::Chart(QWidget* parent) : QWidget(parent) {
  setObjectName("Chart");
  setMinimumSize(200, 110);
  setMouseTracking(true);
}

void Chart::Show(const doc::Trend& trend, doc::Metric metric,
                 const std::string& highlighted) {
  metric_ = metric;
  highlighted_ = highlighted;
  sampled_ = !trend.empty();
  lines_.clear();
  const std::vector<std::string>& all = trend.elements();
  for (std::size_t e = 0; e < all.size(); ++e) {
    lines_.push_back(
        {all[e], static_cast<int>(e), trend.Series(all[e], metric)});
  }
  setAccessibleName(Q(doc::TitleOf(metric)));
  update();
}

void Chart::paintEvent(QPaintEvent* /*event*/) {
  const qtui::Colors& c = qtui::Current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QFont title = qtui::UiFont(qtui::kWordsSize);
  title.setBold(true);
  p.setFont(title);
  p.setPen(c.text);
  const QString name = Q(doc::TitleOf(metric_));
  p.drawText(QPointF(8, 16), name);
  p.setFont(qtui::UiFont(qtui::kWordsSize));
  p.setPen(c.muted);
  p.drawText(QPointF(14 + QFontMetrics(title).horizontalAdvance(name), 16),
             Q(doc::UnitOf(metric_)));
  area_ = QRectF(rect()).adjusted(46, 28, -14, -22);
  if (!Measure()) {
    p.drawText(area_, Qt::AlignCenter | Qt::TextWordWrap,
               sampled_ ? "No element knows this number"
                        : "Its lines come when it runs");
    return;
  }
  DrawGrid(p);
  for (const Line& line : lines_) {
    if (line.element != highlighted_) DrawLine(p, line);
  }
  for (const Line& line : lines_) {
    if (line.element == highlighted_) DrawLine(p, line);
  }
  DrawTold(p);
}

void Chart::mouseMoveEvent(QMouseEvent* event) {
  mouse_x_ = event->position().x();
  update();
}

void Chart::leaveEvent(QEvent* /*event*/) {
  mouse_x_ = -1;
  update();
}

bool Chart::Measure() {
  double end = -1, first = std::numeric_limits<double>::max(), high = 0;
  bool any = false;
  for (const Line& line : lines_) {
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
  for (const Line& line : lines_) {
    for (const auto& at : line.points) {
      if (at.ms >= start_ && Known(at.value)) high = std::max(high, at.value);
    }
  }
  top_ = doc::ScaleTop(high);
  return true;
}

QPointF Chart::At(double ms, double value) const {
  return {area_.right() - (end_ - ms) / span_ * area_.width(),
          area_.bottom() - std::min(value / top_, 1.0) * area_.height()};
}

// Lines across at round values; ticks along at round seconds.
void Chart::DrawGrid(QPainter& p) const {
  const qtui::Colors& c = qtui::Current();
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
               Qt::AlignRight | Qt::AlignVCenter, Tick(v, top_ / across));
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

void Chart::DrawLine(QPainter& p, const Line& line) const {
  QColor color = qtui::SeriesColor(line.color);
  const bool over = line.element == highlighted_;
  if (!highlighted_.empty() && !over) color.setAlpha(60);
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
  p.setBrush(Qt::NoBrush);
  if (over) {
    p.setPen(QPen(color, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    return;
  }
  // Two thin ones, one below the other, look like one of twice the width; Qt
  // needs a tenth of the time for them.
  p.setPen(QPen(color, 1));
  p.drawPath(path);
  p.drawPath(path.translated(0, 1));
}

// Under the mouse: a line down at that time, and each element's value.
void Chart::DrawTold(QPainter& p) const {
  const qtui::Colors& c = qtui::Current();
  if (mouse_x_ < area_.left() || mouse_x_ > area_.right()) return;
  const double ms = end_ - (area_.right() - mouse_x_) / area_.width() * span_;
  p.setPen(QPen(c.line_strong, 1, Qt::DashLine));
  p.drawLine(QPointF(mouse_x_, area_.top()), QPointF(mouse_x_, area_.bottom()));
  struct Value {
    QString text;
    double value;
    QColor color;
  };
  std::vector<Value> values;
  double shown_ms = ms;
  for (const Line& line : lines_) {
    const doc::Trend::Timed* near = nullptr;
    for (const auto& at : line.points) {
      if (at.ms < start_ || !Known(at.value)) continue;
      if (!near || std::abs(at.ms - ms) < std::abs(near->ms - ms)) {
        near = &at;
      }
    }
    if (!near) continue;
    shown_ms = near->ms;
    const QColor color = qtui::SeriesColor(line.color);
    p.setPen(QPen(c.panel, 2));
    p.setBrush(color);
    p.drawEllipse(At(near->ms, near->value), 4, 4);
    values.push_back(
        {Q(line.element) + "  " + Q(doc::Said(metric_, near->value)),
         near->value, color});
  }
  if (values.empty()) return;
  // The highest first: as the lines lie. As many as there is room for.
  std::ranges::stable_sort(values, std::greater<>(), &Value::value);
  p.setFont(qtui::UiFont(8));
  const QFontMetrics fm = p.fontMetrics();
  const auto room = static_cast<std::size_t>(
      std::max(1.0, ((area_.height() - 14) / fm.height()) - 1));
  if (values.size() > room) values.resize(room);
  const QString when = Ago(end_ - shown_ms);
  int wide = fm.horizontalAdvance(when);
  for (const Value& v : values) {
    wide = std::max(wide, fm.horizontalAdvance(v.text));
  }
  const double w = wide + 28;
  const double h = 10 + fm.height() * (static_cast<double>(values.size()) + 1);
  double x = mouse_x_ + 10;
  if (x + w > width() - 4.0) x = mouse_x_ - 10 - w;  // flips at the side
  x = std::clamp(x, 4.0, std::max(4.0, width() - 4.0 - w));  // never out
  const QRectF box(x, area_.top() + 4, w, h);
  p.setPen(c.line);
  p.setBrush(c.raised);
  p.drawRoundedRect(box, 5, 5);
  p.setPen(c.muted);
  p.drawText(QPointF(box.left() + 8, box.top() + 4 + fm.ascent()), when);
  double y = box.top() + 4;
  for (const Value& v : values) {
    y += fm.height();
    p.setPen(Qt::NoPen);
    p.setBrush(v.color);
    p.drawEllipse(QPointF(box.left() + 12, y + fm.height() / 2.0), 3.5, 3.5);
    p.setPen(c.text);
    p.drawText(QPointF(box.left() + 20, y + fm.ascent()), v.text);
  }
}

}  // namespace gps::ui
