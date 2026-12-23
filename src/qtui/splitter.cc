// splitter.cc – see splitter.h.
// SPDX-License-Identifier: MIT
#include "qtui/splitter.h"

#include <array>

#include <QApplication>
#include <QColor>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPoint>
#include <QRect>
#include <QSplitter>
#include <QSplitterHandle>
#include <QWidget>
#include <Qt>

#include "qtui/theme.h"

namespace gps::qtui {
namespace {

constexpr int kWidth = 5;  // the border's grip; its line is drawn inside
constexpr int kProbe = 4;  // how far a meeting border is looked for

class Handle : public QSplitterHandle {
 public:
  Handle(Qt::Orientation orientation, QSplitter* parent)
      : QSplitterHandle(orientation, parent) {
    setMouseTracking(true);  // the cursor shows a meeting point
  }

  void Light(bool on) {
    lit_ = on;
    update();
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    QPainter p(this);
    const Colors& c = Current();
    const bool on = lit_ || hover_ || held_;
    const int thick = on ? 3 : 1;
    const QRect r = rect();
    const QRect line =
        orientation() == Qt::Horizontal  // the panes side by side
            ? QRect(r.center().x() - thick / 2, r.top(), thick, r.height())
            : QRect(r.left(), r.center().y() - thick / 2, r.width(), thick);
    p.fillRect(r, c.panel);
    p.fillRect(line, on ? c.accent : c.line);
  }

  void enterEvent(QEnterEvent* event) override {
    hover_ = true;
    update();
    QSplitterHandle::enterEvent(event);
  }

  void leaveEvent(QEvent* event) override {
    hover_ = false;
    unsetCursor();
    update();
    QSplitterHandle::leaveEvent(event);
  }

  void mousePressEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton) {
      held_ = true;
      partner_ = Meeting(event->globalPosition().toPoint());
      if (partner_) partner_->Light(true);
      update();
    }
    QSplitterHandle::mousePressEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    const QPoint at = event->globalPosition().toPoint();
    if (!held_) {
      if (Meeting(at)) {
        setCursor(Qt::SizeAllCursor);
      } else {
        unsetCursor();  // the splitter's own, by direction
      }
      return;
    }
    QSplitterHandle::mouseMoveEvent(event);
    if (!partner_) return;
    auto* other = static_cast<Splitter*>(partner_->splitter());
    const QPoint there = other->mapFromGlobal(at);
    const int pos =
        other->orientation() == Qt::Horizontal ? there.x() : there.y();
    other->MoveBorder(other->indexOf(partner_), pos - kWidth / 2);
  }

  void mouseReleaseEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton) {
      held_ = false;
      if (partner_) partner_->Light(false);
      partner_ = nullptr;
      update();
    }
    QSplitterHandle::mouseReleaseEvent(event);
  }

 private:
  // The border of the other direction right beside the point, if any.
  Handle* Meeting(QPoint global) const {
    const std::array<QPoint, 4> around{
        global + QPoint(kProbe, 0), global - QPoint(kProbe, 0),
        global + QPoint(0, kProbe), global - QPoint(0, kProbe)};
    for (const QPoint& point : around) {
      auto* other = dynamic_cast<Handle*>(QApplication::widgetAt(point));
      if (other && other != this && other->orientation() != orientation() &&
          dynamic_cast<Splitter*>(other->splitter())) {
        return other;
      }
    }
    return nullptr;
  }

  bool hover_ = false;
  bool held_ = false;
  bool lit_ = false;  // a meeting border held from the other one
  Handle* partner_ = nullptr;
};

}  // namespace

Splitter::Splitter(Qt::Orientation orientation, QWidget* parent)
    : QSplitter(orientation, parent) {
  setHandleWidth(kWidth);
  setChildrenCollapsible(false);
}

QSplitterHandle* Splitter::createHandle() {
  return new Handle(orientation(), this);
}

}  // namespace gps::qtui
