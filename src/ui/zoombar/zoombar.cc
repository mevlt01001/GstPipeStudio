// zoombar.cc – see zoombar.h.
// SPDX-License-Identifier: MIT
#include "ui/zoombar/zoombar.h"

#include <cmath>

#include <QFrame>
#include <QHBoxLayout>
#include <QString>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "qtui/icons.h"
#include "ui/canvas/canvas.h"

namespace gps::ui {
namespace {

constexpr int kHeight = 32;
constexpr int kSizeWidth = 48;  // "100%", whatever it says

}  // namespace

ZoomBar::ZoomBar(CanvasView* canvas, QWidget* parent)
    : QFrame(parent), size_(new QToolButton) {
  setObjectName("ZoomBar");
  setFixedHeight(kHeight);
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(4, 0, 4, 0);
  row->setSpacing(2);
  const auto add = [&](QToolButton* button, const char* tip, auto what) {
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, canvas, what);
    row->addWidget(button);
  };
  const auto sign = [](qtui::Icon icon) {
    auto* button = new QToolButton;
    button->setIcon(qtui::IconOf(icon, qtui::Ink::kMuted));
    return button;
  };
  size_->setFixedWidth(kSizeWidth);
  auto* fit = new QToolButton;
  fit->setObjectName("Fit");
  fit->setText("Fit");
  add(sign(qtui::Icon::kMinus), "Smaller", [canvas] { canvas->ZoomBy(-1); });
  add(size_, "As large as life", [canvas] { canvas->Zoom(1); });
  add(sign(qtui::Icon::kPlus), "Larger", [canvas] { canvas->ZoomBy(+1); });
  add(fit, "The whole pipeline", [canvas] { canvas->Fit(); });
  const auto tell = [this, canvas] {
    size_->setText(QString("%1%").arg(std::lround(canvas->ZoomLevel() * 100)));
  };
  connect(canvas, &CanvasView::Seen, this, tell);
  tell();
}

}  // namespace gps::ui
