// sidebar.cc – see sidebar.h.
// SPDX-License-Identifier: MIT
#include "ui/sidebar/sidebar.h"

#include <cstddef>

#include <QLabel>
#include <QStackedWidget>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

namespace gps::ui {

SideBar::SideBar(QWidget* parent)
    : QWidget(parent),
      rail_(new QWidget),
      buttons_(new QVBoxLayout(rail_)),
      title_(new QLabel),
      panels_(new QStackedWidget) {
  setObjectName("Side");
  setAttribute(Qt::WA_StyledBackground);
  setMinimumWidth(160);
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 10, 8, 8);
  title_->setObjectName("PaneTitle");
  layout->addWidget(title_);
  layout->addWidget(panels_, 1);
  rail_->setObjectName("Rail");
  rail_->setAttribute(Qt::WA_StyledBackground);
  rail_->setFixedWidth(48);
  buttons_->setContentsMargins(7, 8, 7, 8);
  buttons_->addStretch();
}

SideBar::~SideBar() = default;

void SideBar::Add(const QString& glyph, const QString& title,
                  const QString& tip, QWidget* panel) {
  const int index = static_cast<int>(pages_.size());
  auto* button = new QToolButton;
  button->setObjectName("RailButton");
  button->setText(glyph);
  button->setToolTip(tip);
  button->setAccessibleName(tip);
  button->setCheckable(true);
  connect(button, &QToolButton::clicked, this,
          [this, index] { Choose(index == shown_ ? -1 : index); });
  buttons_->insertWidget(index, button);
  panels_->addWidget(panel);
  pages_.push_back({button, panel, title});
  if (index == 0) Choose(0);
}

void SideBar::Show(const QWidget* panel) {
  for (std::size_t i = 0; i < pages_.size(); ++i) {
    if (pages_[i].panel == panel) Choose(static_cast<int>(i));
  }
}

bool SideBar::Shows(const QWidget* panel) const {
  return !off_ && shown_ >= 0 &&
         pages_[static_cast<std::size_t>(shown_)].panel == panel;
}

void SideBar::SetOff(bool off) {
  off_ = off;
  for (const Page& page : pages_) page.button->setEnabled(!off);
  setVisible(!off && shown_ >= 0);
}

void SideBar::Choose(int index) {
  shown_ = index;
  for (std::size_t i = 0; i < pages_.size(); ++i) {
    pages_[i].button->setChecked(static_cast<int>(i) == index);
  }
  if (index >= 0) {
    const Page& page = pages_[static_cast<std::size_t>(index)];
    title_->setText(page.title);
    panels_->setCurrentWidget(page.panel);
  }
  setVisible(!off_ && index >= 0);
  emit Changed();
}

}  // namespace gps::ui
