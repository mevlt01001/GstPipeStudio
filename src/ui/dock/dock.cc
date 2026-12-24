// dock.cc – see dock.h.
// SPDX-License-Identifier: MIT
#include "ui/dock/dock.h"

#include <algorithm>
#include <utility>

#include <QAbstractButton>
#include <QEnterEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QList>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSize>
#include <QSizePolicy>
#include <QSplitter>
#include <QStackedWidget>
#include <QString>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <Qt>

#include "doc/panechoice/panechoice.h"
#include "doc/standing/standing.h"
#include "qtui/icons.h"
#include "qtui/splitter.h"
#include "qtui/theme.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr int kStrip = 36;
constexpr int kName = 26;
constexpr int kPad = 10;
constexpr int kSignSide = 18;
constexpr int kGap = 7;
constexpr int kLeastPane = 110;
constexpr int kLeastWork = 120;

int& KeptHeight() {  // of the panes, in every tab
  static int height = 236;
  return height;
}

}  // namespace

// A press on it opens its pane; the open one's is lit.
class Dock::Name : public QAbstractButton {
 public:
  explicit Name(const QString& name) {
    setText(name);
    setAccessibleName(name);
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  }

  void SetCount(int count) {
    if (count == count_) return;
    count_ = count;
    setAccessibleName(count > 0 ? text() + ", " + QString::number(count)
                                : text());
    updateGeometry();
    update();
  }

  QSize sizeHint() const override {
    return {(2 * kPad) + fontMetrics().horizontalAdvance(text()) +
                (count_ > 0 ? kGap + PillWidth() : 0),
            kName};
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    const qtui::Colors& c = qtui::Current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (isChecked() || underMouse() || hasFocus()) {
      p.setPen(hasFocus() ? QPen(c.accent) : QPen(Qt::NoPen));
      p.setBrush(isChecked() ? c.accent_soft : c.raised);
      p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    }
    p.setPen(isChecked() || underMouse() ? c.text : c.muted);
    const QRect inside = rect().adjusted(kPad, 0, -kPad, 0);
    p.drawText(inside, Qt::AlignLeft | Qt::AlignVCenter, text());
    if (count_ == 0) return;
    const QRectF pill(inside.right() + 1 - PillWidth(), (height() - 16) / 2.0,
                      PillWidth(), 16);
    p.setPen(Qt::NoPen);
    p.setBrush(c.error);
    p.drawRoundedRect(pill, 8, 8);
    p.setFont(PillFont());
    p.setPen(c.panel);
    p.drawText(pill, Qt::AlignCenter, QString::number(count_));
  }
  void enterEvent(QEnterEvent* event) override {
    update();
    QAbstractButton::enterEvent(event);
  }

 private:
  static QFont PillFont() {
    QFont font = qtui::UiFont(qtui::kSmallSize);
    font.setBold(true);
    return font;
  }
  int PillWidth() const {
    return std::max(16, 10 + QFontMetrics(PillFont())
                                 .horizontalAdvance(QString::number(count_)));
  }

  int count_ = 0;
};

// One line at the right, cut when it is longer; its tip has all of it.
class Dock::Line : public QAbstractButton {
 public:
  Line() {
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }

  void Show(const QString& text, doc::Tone tone, const QString& tip) {
    tone_ = tone;
    tip_ = tip;
    setText(text);
    setAccessibleName(text);
    updateGeometry();
    Fit();
    update();
  }

  QSize sizeHint() const override {
    return {Taken() + fontMetrics().horizontalAdvance(text()) + 1, kName};
  }
  QSize minimumSizeHint() const override {
    return {text().isEmpty() ? 0 : 40, kName};
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    if (text().isEmpty()) return;
    const qtui::Colors& c = qtui::Current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QString shown = Shown();
    int x = width() - fontMetrics().horizontalAdvance(shown) - Taken();
    if (const auto sign = LookOf(tone_)) {
      DrawIcon(p, sign->icon,
               QRectF(x, (height() - kSignSide) / 2.0, kSignSide, kSignSide),
               qtui::ColorOf(sign->ink));
      x += Taken();
    }
    p.setPen(isDown() || (underMouse() && isEnabled() &&
                          cursor().shape() == Qt::PointingHandCursor)
                 ? c.text
                 : c.muted);
    p.drawText(QRect(x, 0, width() - x, height()),
               Qt::AlignLeft | Qt::AlignVCenter, shown);
  }
  void resizeEvent(QResizeEvent* event) override {
    QAbstractButton::resizeEvent(event);
    Fit();
  }

 private:
  int Taken() const {  // by the sign
    return LookOf(tone_) ? kSignSide + kGap : 0;
  }
  QString Shown() const {
    return fontMetrics().elidedText(text(), Qt::ElideRight, width() - Taken());
  }
  void Fit() {
    const bool cut = Shown() != text();
    setToolTip(!tip_.isEmpty() ? tip_ : cut ? text() : "");
  }

  doc::Tone tone_ = doc::Tone::kQuiet;
  QString tip_;
};

Dock::Dock(QWidget* work, QWidget* parent)
    : QWidget(parent),
      split_(new qtui::Splitter(Qt::Vertical)),
      panes_(new QStackedWidget),
      strip_(new QWidget),
      names_(new QHBoxLayout),
      line_(new Line),
      guest_(new Line),
      cancel_(new QToolButton),
      arrow_(new QToolButton) {
  work->setMinimumHeight(kLeastWork);
  panes_->setObjectName("Panes");
  panes_->setAttribute(Qt::WA_StyledBackground);
  panes_->setMinimumHeight(kLeastPane);
  panes_->hide();
  split_->addWidget(work);
  split_->addWidget(panes_);
  split_->setStretchFactor(0, 1);
  connect(split_, &QSplitter::splitterMoved, this,
          [this] { KeptHeight() = panes_->height(); });

  strip_->setObjectName("Strip");
  strip_->setAttribute(Qt::WA_StyledBackground);
  strip_->setFixedHeight(kStrip);
  names_->setSpacing(2);
  auto* row = new QHBoxLayout(strip_);
  row->setContentsMargins(kPad, 0, 8, 0);
  row->setSpacing(12);
  row->addLayout(names_);
  row->addWidget(line_, 1);
  cancel_->setObjectName("StripButton");
  cancel_->setText("Cancel");
  cancel_->hide();
  row->addWidget(cancel_);
  guest_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  guest_->hide();
  row->addWidget(guest_);
  arrow_->setObjectName("FieldButton");
  arrow_->setFocusPolicy(Qt::NoFocus);
  row->addWidget(arrow_);
  connect(cancel_, &QToolButton::clicked, this,
          [this] { emit CancelWanted(); });
  connect(arrow_, &QToolButton::clicked, this, [this] { emit Toggled(); });
  connect(line_, &QAbstractButton::clicked, this, [this] {
    const bool about = standing_.tone == doc::Tone::kError ||
                       standing_.tone == doc::Tone::kWarning;
    if (about && said_.isEmpty()) emit Pressed(doc::Pane::kProblems);
  });

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(split_, 1);
  layout->addWidget(strip_);
  said_timer_.setSingleShot(true);
  connect(&said_timer_, &QTimer::timeout, this, [this] {
    said_.clear();
    Tell();
  });
  Open(doc::Pane::kNone);
}

Dock::~Dock() = default;

void Dock::Add(doc::Pane pane, const QString& name, const QString& tip,
               QWidget* content) {
  auto* button = new Name(name);
  button->setToolTip(tip);
  connect(button, &QAbstractButton::clicked, this, [this, button, pane] {
    button->setChecked(Shows(content_.at(pane)));  // Open() says
    emit Pressed(pane);
  });
  names_->addWidget(button);
  panes_->addWidget(content);
  name_[pane] = button;
  content_[pane] = content;
}

void Dock::Open(doc::Pane pane) {
  for (const auto& [each, button] : name_) button->setChecked(each == pane);
  const auto it = content_.find(pane);
  const bool open = it != content_.end();
  if (open) panes_->setCurrentWidget(it->second);
  const bool was = !panes_->isHidden();
  panes_->setVisible(open);
  if (open && !was) Size();
  arrow_->setIcon(qtui::IconOf(open ? qtui::Icon::kDown : qtui::Icon::kUp,
                               qtui::Ink::kMuted));
  arrow_->setToolTip(open ? "Close it (Ctrl+J)" : "Open the last one (Ctrl+J)");
}

bool Dock::Shows(const QWidget* content) const {
  return !panes_->isHidden() && panes_->currentWidget() == content;
}

void Dock::SetCount(doc::Pane pane, int count) {
  name_.at(pane)->SetCount(count);
}

void Dock::ShowStanding(const doc::Standing& standing) {
  standing_ = standing;
  Tell();
}

void Dock::Say(const QString& text, int ms) {
  said_ = text;
  said_timer_.start(ms);
  Tell();
}

QString Dock::Sentence() const { return line_->text(); }

void Dock::ShowGuest(const QString& who, const QString& last) {
  guest_->setVisible(!who.isEmpty());
  guest_->Show(who.isEmpty() ? "" : who + " is working here", doc::Tone::kQuiet,
               last);
}

QString Dock::Guest() const { return guest_->text(); }

void Dock::Tell() {
  const bool said = !said_.isEmpty();
  line_->Show(said ? said_ : QString::fromStdString(standing_.sentence),
              said ? doc::Tone::kQuiet : standing_.tone, "");
  const bool about = standing_.tone == doc::Tone::kError ||
                     standing_.tone == doc::Tone::kWarning;
  line_->setCursor(about && !said ? Qt::PointingHandCursor : Qt::ArrowCursor);
  cancel_->setVisible(standing_.can_cancel);
}

void Dock::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  Size();  // it may have been changed in another tab
}

void Dock::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  if (!panes_->isHidden()) Size();
}

void Dock::Size() {
  if (panes_->isHidden() || height() < kStrip + kLeastWork + kLeastPane) {
    return;
  }
  const int all = height() - kStrip - split_->handleWidth();
  const int pane = std::clamp(KeptHeight(), kLeastPane, all - kLeastWork);
  split_->setSizes({all - pane, pane});
}

}  // namespace gps::ui
