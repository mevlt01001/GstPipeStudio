// wayview.cc – see wayview.h.
// SPDX-License-Identifier: MIT
#include "ui/elementstudio/wayview.h"

#include <string>
#include <vector>

#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QSizePolicy>
#include <QString>
#include <QToolTip>
#include <QWidget>
#include <Qt>

#include "forge/way/way.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr double kLineX = 13, kIndent = 14;

QString Q(const std::string& text) { return QString::fromStdString(text); }

double HeightOf(const forge::WayStep& s) { return s.about.empty() ? 30 : 46; }

}  // namespace

WayView::WayView(QWidget* parent) : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

WayView::~WayView() = default;

void WayView::Show(const std::vector<forge::WayStep>& steps) {
  steps_ = steps;
  updateGeometry();
  update();
}

void WayView::Choose(int line) {
  chosen_ = line;
  update();
}

QSize WayView::sizeHint() const {
  double height = 0;
  for (const forge::WayStep& s : steps_) height += HeightOf(s);
  return {200, static_cast<int>(height)};
}

const forge::WayStep* WayView::StepAt(QPointF at) const {
  double y = 0;
  for (const forge::WayStep& s : steps_) {
    y += HeightOf(s);
    if (at.y() < y) return &s;
  }
  return nullptr;
}

void WayView::mousePressEvent(QMouseEvent* event) {
  const forge::WayStep* step = StepAt(event->position());
  if (step == nullptr || step->line == 0) return;
  Choose(step->line);
  emit LineChosen(step->line);
}

bool WayView::event(QEvent* event) {
  if (event->type() == QEvent::ToolTip) {
    const auto* help = static_cast<QHelpEvent*>(event);
    const forge::WayStep* s = StepAt(help->pos());
    QToolTip::showText(
        help->globalPos(),
        s == nullptr ? ""
                     : Q(s->title + (s->about.empty() ? "" : "\n") + s->about),
        this);
    return true;
  }
  return QWidget::event(event);
}

void WayView::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) update();
}

void WayView::paintEvent(QPaintEvent* /*event*/) {
  const qtui::Colors& c = qtui::Current();
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QPen(c.line_strong, 2));
  if (!steps_.empty()) {
    painter.drawLine(
        QPointF(kLineX, 16),
        QPointF(kLineX, sizeHint().height() - HeightOf(steps_.back()) + 16));
  }
  double y = 0;
  for (const forge::WayStep& s : steps_) {
    const double tall = HeightOf(s);
    const bool locked = s.line == 0;
    const bool chosen = !locked && s.line == chosen_;
    if (chosen) {
      painter.setPen(Qt::NoPen);
      painter.setBrush(c.accent_soft);
      painter.drawRoundedRect(QRectF(0, y + 1, width(), tall - 2), 6, 6);
    }
    const double r = locked ? 3.5 : 5.5;
    painter.setPen(QPen(chosen ? c.text : c.panel, 2));
    painter.setBrush(locked ? c.line_strong : c.accent);
    painter.drawEllipse(QPointF(kLineX, y + 16), r, r);
    const double x = kLineX + 14 + kIndent * s.depth;
    const double wide = width() - x - 6;
    const QFont title = qtui::UiFont(locked ? 9 : 10);
    painter.setFont(title);
    painter.setPen(locked ? c.muted : c.text);
    painter.drawText(QRectF(x, y + 5, wide, 20),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetrics(title).elidedText(Q(s.title), Qt::ElideRight,
                                                    static_cast<int>(wide)));
    if (!s.about.empty()) {
      const QFont about = locked ? qtui::UiFont(8) : qtui::MonospaceFont(8);
      painter.setFont(about);
      painter.setPen(c.muted);
      painter.drawText(QRectF(x, y + 24, wide, 16),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(about).elidedText(
                           Q(s.about), Qt::ElideRight, static_cast<int>(wide)));
    }
    y += tall;
  }
}

}  // namespace gps::ui
