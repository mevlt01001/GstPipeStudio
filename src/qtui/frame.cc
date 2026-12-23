// frame.cc – see frame.h.
// SPDX-License-Identifier: MIT
#include "qtui/frame.h"

#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QObject>
#include <QPointF>
#include <QWidget>
#include <QWindow>
#include <Qt>

namespace gps::qtui {
namespace {

constexpr double kEdge = 6;  // px from the window's side that resize it

// Watches the window's own events: before its widgets see them.
class Edges : public QObject {
 public:
  explicit Edges(QWidget* window) : QObject(window), window_(window) {}

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    const auto type = event->type();
    if (type == QEvent::Leave) Cursor({});
    if (type != QEvent::MouseMove && type != QEvent::MouseButtonPress) {
      return QObject::eventFilter(watched, event);
    }
    const auto* mouse = static_cast<QMouseEvent*>(event);
    const Qt::Edges at = window_->isMaximized() || window_->isFullScreen()
                             ? Qt::Edges{}
                             : EdgesAt(mouse->position());
    if (type == QEvent::MouseMove && mouse->buttons() == Qt::NoButton) {
      Cursor(at);
    }
    if (type == QEvent::MouseButtonPress && at &&
        mouse->button() == Qt::LeftButton) {
      Cursor({});
      window_->windowHandle()->startSystemResize(at);
      return true;  // the widget under it does not get the press
    }
    return QObject::eventFilter(watched, event);
  }

 private:
  Qt::Edges EdgesAt(QPointF p) const {
    Qt::Edges e;
    if (p.x() < kEdge) e |= Qt::LeftEdge;
    if (p.x() > window_->width() - kEdge) e |= Qt::RightEdge;
    if (p.y() < kEdge) e |= Qt::TopEdge;
    if (p.y() > window_->height() - kEdge) e |= Qt::BottomEdge;
    return e;
  }

  void Cursor(Qt::Edges at) {
    const Qt::CursorShape shape = at == (Qt::LeftEdge | Qt::TopEdge) ||
                                          at == (Qt::RightEdge | Qt::BottomEdge)
                                      ? Qt::SizeFDiagCursor
                                  : at == (Qt::RightEdge | Qt::TopEdge) ||
                                          at == (Qt::LeftEdge | Qt::BottomEdge)
                                      ? Qt::SizeBDiagCursor
                                  : at & (Qt::LeftEdge | Qt::RightEdge)
                                      ? Qt::SizeHorCursor
                                  : at ? Qt::SizeVerCursor
                                       : Qt::ArrowCursor;
    const bool want = shape != Qt::ArrowCursor;
    if (want && !shown_) {
      QGuiApplication::setOverrideCursor(QCursor(shape));
    } else if (want) {
      QGuiApplication::changeOverrideCursor(QCursor(shape));
    } else if (shown_) {
      QGuiApplication::restoreOverrideCursor();
    }
    shown_ = want;
  }

  QWidget* window_;
  bool shown_ = false;  // an override cursor of ours is on
};

}  // namespace

void Frameless(QWidget* window) {
  window->setWindowFlag(Qt::FramelessWindowHint);
  window->createWinId();  // its QWindow, to watch
  window->windowHandle()->installEventFilter(new Edges(window));
}

void MoveWindow(QWidget* bar) {
  if (QWindow* w = bar->window()->windowHandle()) w->startSystemMove();
}

void ToggleMaximized(QWidget* bar) {
  QWidget* w = bar->window();
  if (w->isMaximized()) {
    w->showNormal();
  } else {
    w->showMaximized();
  }
}

}  // namespace gps::qtui
