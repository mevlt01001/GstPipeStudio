// tabs.cc – see tabs.h.
// SPDX-License-Identifier: MIT
#include "ui/tabs/tabs.h"

#include <algorithm>

#include <QEvent>
#include <QIcon>
#include <QRect>
#include <QResizeEvent>
#include <QString>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "qtui/icons.h"

namespace gps::ui {
namespace {

constexpr int kMore = 28;  // the +, square
constexpr int kSign = 12;

}  // namespace

Tabs::Tabs(QWidget* parent) : QTabWidget(parent), more_(new QToolButton(this)) {
  setObjectName("Documents");
  setTabsClosable(true);
  setMovable(true);
  setUsesScrollButtons(true);
  setElideMode(Qt::ElideMiddle);
  tabBar()->setObjectName("DocumentTabs");
  tabBar()->setDrawBase(false);
  tabBar()->installEventFilter(this);
  more_->setObjectName("FieldButton");
  more_->setIcon(qtui::IconOf(qtui::Icon::kPlus, qtui::Ink::kMuted));
  more_->setFixedSize(kMore, kMore);
  more_->setFocusPolicy(Qt::NoFocus);
  more_->setToolTip("A new pipeline, in a tab of its own (Ctrl+N)");
  more_->setAccessibleName("New tab");
  connect(more_, &QToolButton::clicked, this, [this] { emit NewWanted(); });
}

void Tabs::Add(QWidget* page, const QString& name) {
  const int index = addTab(page, name);
  auto* close = new QToolButton;  // the scheme's, not the style's icon
  close->setObjectName("FieldButton");
  close->setIcon(qtui::IconOf(qtui::Icon::kClose, qtui::Ink::kMuted));
  close->setIconSize({kSign, kSign});
  close->setFocusPolicy(Qt::NoFocus);
  close->setToolTip("Close (Ctrl+W)");
  close->setAccessibleName("Close " + name);
  connect(close, &QToolButton::clicked, this,
          [this, page] { emit tabCloseRequested(indexOf(page)); });
  tabBar()->setTabButton(index, QTabBar::RightSide, close);
  setCurrentIndex(index);
}

void Tabs::Tell(QWidget* page, const QString& name, bool changed,
                const QString& tip) {
  const int i = indexOf(page);
  const QString text = QString(name).replace("&", "&&");
  if (tabText(i) != text) setTabText(i, text);
  const bool was = tabBar()->tabData(i).toBool();
  if (was != changed || (changed && tabIcon(i).isNull())) {
    tabBar()->setTabData(i, changed);
    setTabIcon(i, changed ? qtui::IconOf(qtui::Icon::kDot, qtui::Ink::kMuted)
                          : QIcon());
  }
  setTabToolTip(i, tip + (changed ? "\nNot saved yet" : ""));
  Place();
}

void Tabs::Step(int by) {
  setCurrentIndex((currentIndex() + by + count()) % count());
}

void Tabs::resizeEvent(QResizeEvent* event) {
  QTabWidget::resizeEvent(event);
  Place();
}

void Tabs::tabInserted(int index) {
  QTabWidget::tabInserted(index);
  Place();
}

void Tabs::tabRemoved(int index) {
  QTabWidget::tabRemoved(index);
  Place();
}

bool Tabs::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Resize ||
      event->type() == QEvent::LayoutRequest) {
    Place();
  }
  return QTabWidget::eventFilter(watched, event);
}

void Tabs::Place() {
  if (more_ == nullptr || count() == 0) return;
  const QRect last = tabBar()->tabRect(count() - 1);
  const int x =
      std::min(tabBar()->x() + last.right() + 6, width() - more_->width() - 4);
  more_->move(x, tabBar()->y() + ((tabBar()->height() - kMore) / 2));
  more_->raise();
}

}  // namespace gps::ui
