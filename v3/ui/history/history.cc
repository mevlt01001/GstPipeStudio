// history.cc – see history.h.
// SPDX-License-Identifier: MIT
#include "ui/history/history.h"

#include <string>

#include <QDate>
#include <QDateTime>
#include <QEvent>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLocale>
#include <QPushButton>
#include <QString>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>
#include <Qt>

#include "doc/timeline/timeline.h"
#include "doc/versions/versions.h"
#include "qtui/rows.h"
#include "qtui/theme.h"

namespace gps::ui {
namespace {

constexpr int kPathRole = Qt::UserRole;

QString Q(const std::string& text) { return QString::fromStdString(text); }

}  // namespace

QString WhenText(const QDateTime& when, const QDateTime& now) {
  const QDate day = when.date();
  const QString time = when.toString("HH:mm");
  if (day == now.date()) return "Today " + time;
  if (day == now.date().addDays(-1)) return "Yesterday " + time;
  return QLocale(QLocale::English).toString(day, "d MMM yyyy") + " " + time;
}

HistoryPane::HistoryPane(QWidget* parent)
    : QWidget(parent),
      note_(new QLabel),
      list_(new QListWidget),
      back_(new QPushButton("Go Back to This Version")) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  note_->setObjectName("Muted");
  note_->setWordWrap(true);
  layout->addWidget(note_);
  layout->addWidget(list_, 1);
  layout->addWidget(back_);
  qtui::UseRows(*list_);
  list_->setMouseTracking(true);
  back_->setToolTip("A change like any other: Ctrl+Z takes it back");
  connect(back_, &QPushButton::clicked, this, [this] { Ask(); });
  connect(list_, &QListWidget::itemActivated, this, [this] { Ask(); });
  connect(list_, &QListWidget::itemSelectionChanged, this,
          [this] { back_->setEnabled(!list_->selectedItems().empty()); });
  Show("");
}

HistoryPane::~HistoryPane() = default;

void HistoryPane::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (qtui::IsSchemeChange(*event)) list_->viewport()->update();
}

void HistoryPane::Show(const std::string& file) {
  list_->clear();
  const QDateTime now = QDateTime::currentDateTime();
  if (!file.empty()) {
    for (const doc::Moment& m : doc::Timeline(file)) {
      const QDateTime when =
          QDateTime::fromString(Q(m.version.saved), Qt::ISODateWithMs)
              .toLocalTime();
      const QString text =
          when.isValid() ? WhenText(when, now) : Q(m.version.saved);
      auto* item = qtui::MakeRow({text, "Then: " + Q(m.then), false, false});
      item->setData(kPathRole, Q(m.version.path));
      item->setToolTip("As it was until " + text + "\nThen: " + Q(m.then));
      list_->addItem(item);  // the list owns it
    }
  }
  const bool any = list_->count() > 0;
  note_->setText(any            ? "Each row is how it was until that time."
                 : file.empty() ? "This pipeline is not saved yet. From the "
                                  "second save on, what a save goes over is "
                                  "kept here."
                                : "Nothing yet. What the next save goes over "
                                  "is kept here.");
  list_->setVisible(any);
  back_->setVisible(any);
  back_->setEnabled(false);
  static_cast<QVBoxLayout*>(layout())->setAlignment(
      note_, any ? Qt::Alignment() : Qt::AlignTop);
}

void HistoryPane::Ask() {
  const QListWidgetItem* item = list_->currentItem();
  if (item == nullptr) return;
  emit Wanted(item->data(kPathRole).toString().toStdString(), item->text());
}

}  // namespace gps::ui
