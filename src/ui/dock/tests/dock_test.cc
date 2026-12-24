// dock_test.cc – the strip's names, its sentence and the height the panes
// share.
// SPDX-License-Identifier: MIT
#include "ui/dock/dock.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include <QAbstractButton>
#include <QApplication>
#include <QObject>
#include <QSplitter>
#include <QString>
#include <QTest>
#include <QToolButton>
#include <QWidget>

#include "doc/panechoice/panechoice.h"
#include "doc/standing/standing.h"
#include "qtui/theme.h"
#include "testing/check.h"

using gps::doc::Pane;
using gps::doc::Tone;
using gps::ui::Dock;

namespace {

QAbstractButton* Named(const Dock& dock, const QString& name) {
  const auto all = dock.findChildren<QAbstractButton*>();
  const auto it = std::ranges::find_if(
      all, [&name](const QAbstractButton* b) { return b->text() == name; });
  return it == all.end() ? nullptr : *it;
}

struct Made {
  QWidget* problems = new QWidget;
  QWidget* log = new QWidget;
  Dock dock{new QWidget};
  Made() {
    dock.Add(Pane::kProblems, "Problems", "", problems);
    dock.Add(Pane::kLog, "Log", "", log);
    dock.resize(900, 600);
    dock.show();
  }
};

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  Made a;
  std::vector<Pane> pressed;
  QObject::connect(&a.dock, &Dock::Pressed, &a.dock,
                   [&pressed](Pane pane) { pressed.push_back(pane); });

  std::puts("-- only the strip, until it is told to open");
  GPS_CHECK(!a.problems->isVisible() && !a.log->isVisible());
  Named(a.dock, "Log")->click();
  GPS_CHECK(pressed == std::vector<Pane>{Pane::kLog});
  GPS_CHECK(!Named(a.dock, "Log")->isChecked());
  a.dock.Open(Pane::kLog);
  GPS_CHECK(a.log->isVisible() && a.dock.Shows(a.log));
  GPS_CHECK(Named(a.dock, "Log")->isChecked());
  a.dock.Open(Pane::kProblems);
  GPS_CHECK(a.problems->isVisible() && !a.log->isVisible());

  std::puts("-- its height is every tab's");
  auto* split = a.dock.findChild<QSplitter*>();
  split->setSizes({300, 260});
  emit split->splitterMoved(300, 1);
  const int height = a.problems->height();
  Made b;
  b.dock.Open(Pane::kLog);
  QApplication::processEvents();
  GPS_CHECK_EQ(b.log->height(), height);
  a.dock.Open(Pane::kNone);
  GPS_CHECK(!a.problems->isVisible());

  std::puts("-- the sentence: how things are, what was just done, the way on");
  a.dock.ShowStanding({Tone::kGood, "Checked", "Ready to run.", false});
  GPS_CHECK_EQ(a.dock.Sentence().toStdString(), "Ready to run.");
  Named(a.dock, "Ready to run.")->click();
  GPS_CHECK_EQ(pressed.size(), 1U);  // nothing more to see
  a.dock.Say("Saved.", 200);
  GPS_CHECK_EQ(a.dock.Sentence().toStdString(), "Saved.");
  a.dock.ShowStanding({Tone::kError, "1 problem", "1 problem: x", true});
  GPS_CHECK_EQ(a.dock.Sentence().toStdString(), "Saved.");
  GPS_CHECK(QTest::qWaitFor([&] { return a.dock.Sentence() == "1 problem: x"; },
                            2000));
  Named(a.dock, "1 problem: x")->click();
  GPS_CHECK(pressed.back() == Pane::kProblems);
  GPS_CHECK(Named(a.dock, "Cancel")->isVisible());

  std::puts("-- too long for its place: cut, and whole in its tip");
  a.dock.resize(420, 600);
  const QString text = "A sentence that is much longer than the strip is wide";
  a.dock.ShowStanding({Tone::kQuiet, "", text.toStdString(), false});
  QApplication::processEvents();
  GPS_CHECK_EQ(Named(a.dock, text)->toolTip().toStdString(),
               text.toStdString());
  GPS_CHECK_EQ(a.dock.width(), 420);
  return gps::testing::Finish("dock_test");
}
