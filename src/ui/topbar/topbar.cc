// topbar.cc – see topbar.h.
// SPDX-License-Identifier: MIT
#include "ui/topbar/topbar.h"

#include <QAbstractButton>
#include <QAction>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QSize>
#include <QSizePolicy>
#include <QString>
#include <QStyle>
#include <QToolButton>
#include <QWidget>
#include <Qt>

#include "doc/standing/standing.h"
#include "qtui/frame.h"
#include "qtui/icons.h"
#include "qtui/theme.h"
#include "ui/look/look.h"

namespace gps::ui {
namespace {

constexpr int kHeight = 48;
constexpr int kMark = 22;
// Below these widths the bar leaves a part out; Run never goes off the side.
constexpr int kWordFrom = 940;
constexpr int kUndoFrom = 800;

const char* ToneName(doc::Tone tone) {  // as the style sheet knows it
  switch (tone) {
    case doc::Tone::kQuiet:
      return "quiet";
    case doc::Tone::kGood:
    case doc::Tone::kLive:
      return "live";
    case doc::Tone::kWarning:
      return "warning";
    case doc::Tone::kError:
      return "error";
  }
  return "";
}

}  // namespace

// Looks like a field to search in; opens the palette, which has the real one.
class TopBar::Field : public QAbstractButton {
 public:
  explicit Field(QAction* action) : keys_(action->shortcut()) {
    setObjectName("Search");
    setText("Search commands and elements");
    setAccessibleName(text());
    setToolTip(text() + " (" + Keys() + ")");
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMaximumWidth(kWidest);
    connect(this, &QAbstractButton::clicked, action, &QAction::trigger);
  }

  QSize sizeHint() const override { return {kWidest, kField}; }
  QSize minimumSizeHint() const override { return {kField + 4, kField}; }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    const qtui::Colors& c = qtui::Current();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(underMouse() ? c.line_strong : c.outline));
    p.setBrush(c.background);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    DrawIcon(p, qtui::Icon::kSearch,
             QRectF(10, (height() - kSign) / 2.0, kSign, kSign), c.muted);
    int right = width() - 10;
    const QFont small = qtui::MonospaceFont(7.8);
    const int cap = QFontMetrics(small).horizontalAdvance(Keys()) + 10;
    const QFontMetrics metrics(font());
    if (kText + metrics.horizontalAdvance(text()) + 12 + cap < right) {
      const QRectF key(right - cap + 0.5, (height() - 17) / 2.0, cap, 17);
      p.setPen(QPen(c.outline));
      p.setBrush(Qt::NoBrush);
      p.drawRoundedRect(key, 4, 4);
      p.setPen(c.muted);
      p.setFont(small);
      p.drawText(key, Qt::AlignCenter, Keys());
      right -= cap;
    }
    p.setFont(font());
    p.setPen(c.muted);
    const QRect words(kText, 0, right - kText, height());
    if (words.width() < 40) return;
    p.drawText(words, Qt::AlignLeft | Qt::AlignVCenter,
               metrics.elidedText(text(), Qt::ElideRight, words.width()));
  }

 private:
  static constexpr int kWidest = 300;
  static constexpr int kField = 30;
  static constexpr int kSign = 16;
  static constexpr int kText = 34;

  QString Keys() const {  // "Ctrl K"
    return keys_.toString(QKeySequence::NativeText).replace('+', ' ');
  }

  QKeySequence keys_;
};

TopBar::TopBar(QMenuBar* menus, const Actions& actions, QWidget* parent)
    : QWidget(parent),
      row_(new QHBoxLayout(this)),
      undo_(Button(actions.undo, "BarIcon")),
      redo_(Button(actions.redo, "BarIcon")),
      search_(new Field(actions.search)),
      word_(new QToolButton),
      check_(Button(actions.check, "Check")),
      run_(Button(actions.run, "Run")),
      stop_(Button(actions.stop, "Stop")) {
  setObjectName("TopBar");
  setAttribute(Qt::WA_StyledBackground);
  setFixedHeight(kHeight);
  row_->setContentsMargins(12, 0, 8, 0);
  row_->setSpacing(6);
  auto* mark = new QLabel;
  mark->setObjectName("Brand");
  mark->setPixmap(qtui::Mark().pixmap(QSize(kMark, kMark), devicePixelRatio()));
  mark->setAccessibleName("GstPipeStudio");
  row_->addWidget(mark);
  menus->setNativeMenuBar(false);  // in the bar, not the desktop's
  menus->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  row_->addWidget(menus, 0, Qt::AlignVCenter);

  undo_->setIcon(qtui::IconOf(qtui::Icon::kUndo));
  redo_->setIcon(qtui::IconOf(qtui::Icon::kRedo));
  for (QToolButton* b : {undo_, redo_}) {
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    b->setIconSize({18, 18});
    row_->addWidget(b);
  }
  // The field stands in the middle of what is left, and gives way first.
  row_->addStretch(1);
  row_->addWidget(search_, 100);
  row_->addStretch(1);

  word_->setObjectName("Word");
  word_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  word_->setIconSize({16, 16});
  word_->setCursor(Qt::PointingHandCursor);
  word_->setFocusPolicy(Qt::NoFocus);
  connect(word_, &QToolButton::clicked, this, [this] { emit WordPressed(); });
  row_->addWidget(word_);
  row_->addWidget(check_);
  run_->setIcon(qtui::IconOf(qtui::Icon::kRun, qtui::Ink::kOnRun));
  stop_->setIcon(qtui::IconOf(qtui::Icon::kStop, qtui::Ink::kError));
  for (QToolButton* b : {run_, stop_}) {
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setIconSize({14, 14});
    row_->addWidget(b);
  }
  stop_->hide();
  row_->addSpacing(6);

  // The window's own: it has no title bar of the desktop's.
  connect(Own(qtui::Icon::kMinimize, "WindowButton", "Minimize"),
          &QToolButton::clicked, this, [this] { window()->showMinimized(); });
  maximize_ = Own(qtui::Icon::kMaximize, "WindowButton", "Maximize");
  connect(maximize_, &QToolButton::clicked, this,
          [this] { qtui::ToggleMaximized(this); });
  connect(Own(qtui::Icon::kClose, "WindowClose", "Close"),
          &QToolButton::clicked, this, [this] { window()->close(); });
}

TopBar::~TopBar() = default;

// Not the action's default button: its icon and its words are the bar's.
QToolButton* TopBar::Button(QAction* action, const char* name) {
  auto* button = new QToolButton(this);
  button->setObjectName(name);  // its look: qtui's style sheet
  button->setText(action->text().remove('&'));
  button->setAccessibleName(button->text());
  button->setCursor(Qt::PointingHandCursor);
  button->setFocusPolicy(Qt::NoFocus);
  const auto follow = [button, action] {
    button->setEnabled(action->isEnabled());
    button->setToolTip(action->toolTip());
  };
  connect(button, &QToolButton::clicked, action, &QAction::trigger);
  connect(action, &QAction::changed, button, follow);
  follow();
  return button;
}

QToolButton* TopBar::Own(qtui::Icon icon, const char* name, const char* tip) {
  auto* button = new QToolButton;
  button->setObjectName(name);
  button->setIcon(qtui::IconOf(icon, qtui::Ink::kMuted));
  button->setIconSize({16, 16});
  button->setToolTip(tip);
  button->setAccessibleName(tip);
  button->setFocusPolicy(Qt::NoFocus);
  row_->addWidget(button);
  return button;
}

void TopBar::ShowStanding(const doc::Standing& standing, bool running) {
  word_->setText(QString::fromStdString(standing.word));
  word_->setToolTip(QString::fromStdString(standing.sentence));
  const auto look = LookOf(standing.tone);
  word_->setIcon(look ? qtui::IconOf(look->icon, look->ink) : QIcon());
  word_->setProperty("tone", ToneName(standing.tone));
  check_->setObjectName(standing.check_first ? "Primary" : "Check");
  for (QToolButton* drawn : {word_, check_}) {  // the sheet looks at it again
    drawn->style()->unpolish(drawn);
    drawn->style()->polish(drawn);
  }
  run_->setVisible(!running);
  stop_->setVisible(running);
  Fit();
}

QString TopBar::Word() const { return word_->text(); }

void TopBar::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) qtui::MoveWindow(this);
  QWidget::mousePressEvent(event);
}

void TopBar::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) qtui::ToggleMaximized(this);
  QWidget::mouseDoubleClickEvent(event);
}

void TopBar::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  Fit();
}

bool TopBar::eventFilter(QObject* watched, QEvent* event) {
  if (watched == window() && event->type() == QEvent::WindowStateChange) {
    const bool big = window()->isMaximized();
    maximize_->setIcon(qtui::IconOf(
        big ? qtui::Icon::kRestore : qtui::Icon::kMaximize, qtui::Ink::kMuted));
    maximize_->setToolTip(big ? "Restore" : "Maximize");
  }
  return QWidget::eventFilter(watched, event);
}

void TopBar::Fit() {
  word_->setVisible(width() >= kWordFrom && !word_->text().isEmpty());
  undo_->setVisible(width() >= kUndoFrom);
  redo_->setVisible(width() >= kUndoFrom);
}

void TopBar::changeEvent(QEvent* event) {
  QWidget::changeEvent(event);
  if (event->type() == QEvent::ParentChange && window() != this) {
    window()->installEventFilter(this);  // its maximized state
  }
}

}  // namespace gps::ui
