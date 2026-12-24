// stage.cc – see stage.h.
// SPDX-License-Identifier: MIT
#include "ui/stage/stage.h"

#include <algorithm>
#include <variant>

#include <QColor>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "doc/view/view.h"
#include "qtui/icons.h"
#include "qtui/theme.h"
#include "ui/beginpage/beginpage.h"
#include "ui/canvas/canvas.h"
#include "ui/findbar/findbar.h"
#include "ui/inspector/inspector.h"
#include "ui/zoombar/zoombar.h"

namespace gps::ui {
namespace {

constexpr int kEdge = 12;  // from the canvas's edges
constexpr int kInspector = 300;
constexpr int kFoot = 44;  // the zoom's room, under the inspector too

}  // namespace

// Drawn, not an effect: that would draw everything over it twice.
class Stage::Shadow : public QWidget {
 public:
  static constexpr int kReach = 14;
  explicit Shadow(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    constexpr int kDark = 9;
    constexpr int kLight = 3;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, qtui::IsDark() ? kDark : kLight));
    for (int i = 0; i < kReach; ++i) {
      p.drawRoundedRect(QRectF(rect()).adjusted(i, i, -i, -i), kReach, kReach);
    }
  }
};

Stage::Stage(CanvasView* canvas, FindBar* find, QWidget* parent)
    : QWidget(parent),
      canvas_(canvas),
      shadow_(new Shadow(this)),
      inspector_(new Inspector(this)),
      find_(find),
      zoom_(new ZoomBar(canvas, this)),
      begin_(new BeginPage(this)),
      outside_(new QToolButton(this)) {
  canvas_->setParent(this);
  canvas_->lower();
  find_->setParent(this);
  find_->hide();
  connect(canvas_, &CanvasView::Seen, this,
          [this] { begin_->setVisible(canvas_->empty()); });
  outside_->setObjectName("Outside");
  outside_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  outside_->setIcon(qtui::IconOf(qtui::Icon::kOutside, qtui::Ink::kMuted));
  outside_->setToolTip("What can be set when it is run, or used as a template");
  connect(outside_, &QToolButton::clicked, this, [this] {
    if (listed_) {
      emit inspector_->CloseWanted();
    } else {
      ListOutside();
    }
  });
  connect(inspector_, &Inspector::CloseWanted, this, [this] {
    listed_ = false;
    emit Closed();
    canvas_->setFocus();
  });
  shadow_->hide();
  inspector_->hide();
  outside_->hide();
}

Stage::~Stage() = default;

void Stage::Show(const doc::Shown& shown, const doc::Values& outside) {
  parameters_ = outside;
  outside_->setText(QString("%1 set from outside").arg(outside.size()));
  outside_->setVisible(!outside.empty());
  const bool nothing = std::holds_alternative<std::monostate>(shown);
  if (listed_ && nothing) {
    inspector_->ShowOutside(outside);
  } else {
    listed_ = false;
    const bool there = inspector_->Show(shown);
    inspector_->setVisible(there);
  }
  Place();
}

void Stage::ListOutside() {
  listed_ = true;
  inspector_->ShowOutside(parameters_);
  inspector_->show();
  Place();
}

void Stage::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  Place();
}

void Stage::Place() {
  canvas_->setGeometry(rect());
  const int wide = std::min(kInspector, width() - (2 * kEdge));
  inspector_->setGeometry(width() - wide - kEdge, kEdge, wide,
                          height() - (2 * kEdge) - kFoot);
  const int covered = inspector_->isHidden() ? 0 : wide + kEdge;
  canvas_->Cover(covered, kFoot);
  zoom_->adjustSize();
  zoom_->move(width() - zoom_->width() - kEdge,
              height() - zoom_->height() - kEdge);
  find_->adjustSize();
  find_->move(std::max((width() - covered - find_->width()) / 2, kEdge), kEdge);
  begin_->adjustSize();
  begin_->move(rect().center() - begin_->rect().center());
  shadow_->setGeometry(
      inspector_->geometry().adjusted(-Shadow::kReach, -Shadow::kReach + 3,
                                      Shadow::kReach, Shadow::kReach + 3));
  shadow_->setVisible(!inspector_->isHidden());
  outside_->adjustSize();
  outside_->move(kEdge, kEdge);
}

}  // namespace gps::ui
