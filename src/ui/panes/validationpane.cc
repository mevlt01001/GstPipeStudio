// validationpane.cc – see validationpane.h.
// SPDX-License-Identifier: MIT
#include "ui/panes/validationpane.h"

#include <cstdio>
#include <string>

#include <QColor>
#include <QEvent>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QString>
#include <QStringList>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "os/packages/packages.h"
#include "qtui/theme.h"
#include "ui/installrow/installrow.h"

namespace gps::ui {
namespace {

QString Q(const std::string& text) { return QString::fromStdString(text); }

std::string StatusText(engine::Report::Status status) {
  switch (status) {
    case engine::Report::Status::kOk:
      return "OK";
    case engine::Report::Status::kError:
      return "Error";
    case engine::Report::Status::kTimeout:
      return "Timed out";
    case engine::Report::Status::kPadMissing:
      return "A pad never came";
  }
  return "";
}

}  // namespace

ValidationPane::ValidationPane(QWidget* parent)
    : QWidget(parent),
      status_(new QLabel),
      rows_(new QTreeWidget),
      install_(new InstallRow) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  status_->setWordWrap(true);
  status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(status_);
  rows_->setHeaderLabels({"Element", "Pad", "Problem"});
  rows_->setRootIsDecorated(false);
  rows_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  layout->addWidget(rows_, 1);
  layout->addWidget(install_);
  connect(rows_, &QTreeWidget::itemClicked, this,
          [this](QTreeWidgetItem* item) {
            const std::string element = item->text(0).toStdString();
            if (!element.empty()) emit ElementClicked(element);
          });
  ShowText("Not validated yet");
}

ValidationPane::~ValidationPane() = default;

void ValidationPane::Show(const doc::Validation& validation) {
  const engine::Report& r = validation.report;
  rows_->clear();
  const bool ok = r.status == engine::Report::Status::kOk;
  char ms[32];
  std::snprintf(ms, sizeof ms, " · %.0f ms", r.ms);
  std::string head =
      StatusText(r.status) +
      (ok ? (r.complete ? " · complete" : " · not complete") : "") +
      (r.ms > 0 ? ms : "");
  if (!r.message.empty()) head += " — " + r.message;
  status_->setText(Q(head));
  tone_ = !ok ? Tone::kError : r.complete ? Tone::kGood : Tone::kWarning;

  if (!r.error_element.empty()) Row(r.error_element, "", r.message, true);
  for (const engine::Diagnostic& d : r.diagnostics) {
    Row(d.element, d.pad, d.message, d.is_error);
  }
  for (const engine::LinkRefusal& l : r.refused) {
    Row(l.src.element, model::PadText(l.src),
        "link to " + model::DisplayName(l.sink) + " refused: " + l.reason,
        true);
  }
  for (const model::SrcPadKey& k : r.missing) {
    Row(k.element, model::PadText(k), "the pad never came", true);
  }
  for (const engine::PadReport& p : r.pads) {
    if (p.linked || p.temporary_end) continue;
    Row(p.element, p.pad,
        p.is_src ? "its output goes nowhere: click the + beside it, or link it"
                 : "nothing comes in here",
        p.is_src);
  }
  for (const std::string& e : validation.left) {
    Row(e, "", "not played: no source leads to it", false);
  }
  install_->Show(os::InstallCommand(r.absent));
  Color();
}

void ValidationPane::ShowText(const std::string& text) {
  rows_->clear();
  install_->Show("");
  status_->setText(Q(text));
  tone_ = Tone::kMuted;
  Color();
}

void ValidationPane::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) Color();
}

void ValidationPane::Color() {
  const qtui::Colors& c = qtui::Current();
  const QColor tone = tone_ == Tone::kError     ? c.error
                      : tone_ == Tone::kGood    ? c.live
                      : tone_ == Tone::kWarning ? c.warning
                                                : c.muted;
  QPalette palette = status_->palette();
  palette.setColor(QPalette::WindowText, tone);
  status_->setPalette(palette);
  for (int i = 0; i < rows_->topLevelItemCount(); ++i) {
    QTreeWidgetItem* item = rows_->topLevelItem(i);
    item->setForeground(
        2, item->data(2, Qt::UserRole).toBool() ? c.error : c.warning);
  }
}

int ValidationPane::rows() const { return rows_->topLevelItemCount(); }

void ValidationPane::Row(const std::string& element, const std::string& pad,
                         const std::string& message, bool error) {
  auto* item = new QTreeWidgetItem(QStringList{Q(element), Q(pad), Q(message)});
  item->setData(2, Qt::UserRole, error);
  item->setForeground(2,
                      error ? qtui::Current().error : qtui::Current().warning);
  item->setToolTip(2, Q(message));
  rows_->addTopLevelItem(item);  // the tree owns it
}

}  // namespace gps::ui
