// disknotice.cc – see disknotice.h.
// SPDX-License-Identifier: MIT
#include "ui/disknotice/disknotice.h"

#include <functional>
#include <string>
#include <utility>

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QString>

#include "doc/session/session.h"
#include "qtui/filewatch.h"

namespace gps::ui {

DiskNotice::DiskNotice(doc::Session& session, std::function<bool()> can_take)
    : session_(session),
      can_take_(std::move(can_take)),
      text_(new QLabel),
      take_(new QPushButton("Read It Again")),
      keep_(new QPushButton("Keep Mine")) {
  setObjectName("Notice");
  text_->setWordWrap(true);
  take_->setToolTip("The document as the file is now; Ctrl+Z goes back");
  keep_->setToolTip(
      "The next save goes over the file; what it held is kept "
      "in the version history");
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(12, 6, 12, 6);
  layout->addWidget(text_, 1);
  layout->addWidget(take_);
  layout->addWidget(keep_);
  hide();
  connect(take_, &QPushButton::clicked, this, [this] {
    if (!can_take_()) {
      emit Said("Not while the pipeline runs");
      return;
    }
    if (const auto why = session_.TakeFile()) {
      emit Said(*why);
      return;
    }
    hide();
    emit Taken();
  });
  connect(keep_, &QPushButton::clicked, this, [this] {
    session_.KeepMine();
    hide();
    emit Settled();
  });
  connect(&watch_, &qtui::FileWatch::Changed, this, [this] { Look(); });
}

DiskNotice::~DiskNotice() = default;

void DiskNotice::Follow() {
  if (session_.path() != file_) {
    file_ = session_.path();
    watch_.Watch(QString::fromStdString(file_));
    hide();
    if (session_.ChangedOnDisk()) Look();  // back from a backup
  }
  if (!isHidden() && !session_.ChangedOnDisk()) hide();  // saved over it
  if (waiting_ && can_take_()) Look();
}

void DiskNotice::Look() {
  waiting_ = !can_take_();
  if (waiting_) return;
  const bool modified = session_.modified();
  const std::string name = file_.substr(file_.rfind('/') + 1);
  switch (session_.CheckDisk()) {
    case doc::OnDisk::kSame:
      hide();
      if (session_.modified() != modified) emit Settled();
      break;
    case doc::OnDisk::kTaken:
      hide();
      emit Taken();
      emit Said("Another program changed " + name +
                ": it was read again. Ctrl+Z goes back");
      break;
    case doc::OnDisk::kChanged:
      Ask("Another program changed " + name +
              ", and it has changes of yours that are not saved.",
          true);
      break;
    case doc::OnDisk::kBroken:
      Ask("Another program changed " + name +
              ", and it cannot be read as it is now.",
          false);
      break;
    case doc::OnDisk::kGone:
      hide();
      emit Settled();
      emit Said(name + " is no longer in its folder. Save writes it again");
      break;
  }
}

void DiskNotice::Ask(const std::string& text, bool can_take_it) {
  text_->setText(QString::fromStdString(text));
  take_->setVisible(can_take_it);
  show();
}

}  // namespace gps::ui
