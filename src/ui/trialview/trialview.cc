// trialview.cc – see trialview.h.
// SPDX-License-Identifier: MIT
#include "ui/trialview/trialview.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "forge/trial/trial.h"
#include "qtui/theme.h"

namespace gps::ui {

// The frames of one side under its name, as large as there is room.
class MovingPicture : public QWidget {
 public:
  explicit MovingPicture(const char* name) : name_(name) {
    setMinimumSize(120, 90);
  }

  void Take(std::vector<std::string> frames) {
    frames_ = std::move(frames);
    setVisible(!frames_.empty());
  }
  std::size_t count() const { return frames_.size(); }
  void ShowFrame(std::size_t at) {
    at_ = at;
    update();
  }
  QSize sizeHint() const override {
    return {forge::kTrialWidth, forge::kTrialHeight + kName};
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    if (frames_.empty()) return;
    const std::string& f = frames_[at_ % frames_.size()];
    const QImage image(reinterpret_cast<const uchar*>(f.data()),
                       forge::kTrialWidth, forge::kTrialHeight,
                       QImage::Format_RGBA8888);
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setPen(qtui::Current().muted);
    p.drawText(QRect(0, 0, width(), kName), Qt::AlignHCenter | Qt::AlignTop,
               name_);
    const QSize size =
        image.size().scaled(width(), height() - kName, Qt::KeepAspectRatio);
    p.drawImage(QRect(QPoint((width() - size.width()) / 2, kName), size),
                image);
  }

 private:
  static constexpr int kName = 20;  // the line above it
  QString name_;
  std::vector<std::string> frames_;
  std::size_t at_ = 0;
};

TrialView::TrialView(QWidget* parent)
    : QWidget(parent),
      before_(new MovingPicture("Before")),
      after_(new MovingPicture("After")),
      arrow_(new QLabel("→")),
      words_(new QLabel),
      use_(new QToolButton) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(12, 8, 12, 8);
  layout->setSpacing(12);
  layout->addWidget(before_, 3);
  layout->addWidget(arrow_);
  layout->addWidget(after_, 3);
  auto* side = new QVBoxLayout;
  words_->setWordWrap(true);
  words_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  use_->setObjectName("Primary");
  use_->setText("Use it in a pipeline");
  use_->setToolTip(
      "Opens a small pipeline with this element in it, ready to run");
  use_->setCursor(Qt::PointingHandCursor);
  side->addStretch();
  side->addWidget(words_);
  side->addSpacing(6);
  side->addWidget(use_, 0, Qt::AlignLeft);
  side->addStretch();
  layout->addLayout(side, 3);
  connect(use_, &QToolButton::clicked, this, [this] { emit UseWanted(); });
  step_.setInterval(1000 / forge::kTrialFps);
  connect(&step_, &QTimer::timeout, this, [this] {
    ++at_;
    before_->ShowFrame(at_);
    after_->ShowFrame(at_);
  });
  ShowText("");
}

TrialView::~TrialView() = default;

void TrialView::Show(const forge::Trial& trial) {
  before_->Take(trial.before);
  after_->Take(trial.after);
  arrow_->setVisible(!trial.before.empty() && !trial.after.empty());
  words_->setText(QString::fromStdString(forge::Summary(trial)));
  use_->setVisible(trial.why.empty());
  if (after_->count() > 1) {
    step_.start();
  } else {
    step_.stop();
  }
}

void TrialView::ShowText(const std::string& text) {
  forge::Trial none;
  none.why = text;
  Show(none);
}

std::string TrialView::text() const { return words_->text().toStdString(); }

}  // namespace gps::ui
