// beginpage.cc – see beginpage.h.
// SPDX-License-Identifier: MIT
#include "ui/beginpage/beginpage.h"

#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kWidth = 440;
constexpr double kTitle = 13;  // points

}  // namespace

BeginPage::BeginPage(QWidget* parent) : QWidget(parent) {
  setObjectName("Begin");
  setFixedWidth(kWidth);
  auto* title = new QLabel("An empty pipeline");
  QFont font = qtui::UiFont(kTitle);
  font.setBold(true);
  title->setFont(font);
  auto* how = new QLabel(
      "Every pipeline begins with a source, changes what the source gives "
      "from element to element, and ends in a sink that shows or saves it.\n\n"
      "Double-click an element in the list on the left and go on with the + "
      "beside it. Or paste a gst-launch command here: Ctrl+V.");
  how->setObjectName("Hint");
  how->setWordWrap(true);
  for (QLabel* l : {title, how}) l->setAlignment(Qt::AlignCenter);

  const auto button = [](const char* name, const char* text, const char* tip) {
    auto* b = new QToolButton;
    b->setObjectName(name);
    b->setText(text);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    return b;
  };
  auto* picture = button("Primary", "Start with a test picture",
                         "A moving picture and a window that shows it, to go "
                         "on from");
  auto* open = button("Second", "Open a pipeline…", "A .conf or .gpsproj file");
  auto* own = button("LinkButton", "Make an effect of your own…",
                     "An element made of blocks: no code needed, and tried on "
                     "a test picture");
  connect(picture, &QToolButton::clicked, this,
          [this] { emit TestPictureWanted(); });
  connect(open, &QToolButton::clicked, this, [this] { emit OpenWanted(); });
  connect(own, &QToolButton::clicked, this, [this] { emit OwnWanted(); });

  auto* ways = new QHBoxLayout;
  ways->setSpacing(8);
  ways->addStretch(1);
  ways->addWidget(picture);
  ways->addWidget(open);
  ways->addStretch(1);
  auto* layout = new QVBoxLayout(this);
  layout->setSpacing(8);
  layout->addWidget(title);
  layout->addWidget(how);
  layout->addSpacing(8);
  layout->addLayout(ways);
  layout->addWidget(own, 0, Qt::AlignCenter);
}

}  // namespace gps::ui
