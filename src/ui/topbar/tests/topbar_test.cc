// topbar_test.cc – the bar's word for each state, and buttons that follow their
// actions.
// SPDX-License-Identifier: MIT
#include "ui/topbar/topbar.h"

#include <cstdio>

#include <QAction>
#include <QApplication>
#include <QKeySequence>
#include <QMenuBar>
#include <QObject>
#include <QToolButton>

#include "commands/commands.h"
#include "qtui/theme.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  using gps::commands::State;
  using gps::commands::Verdict;
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  QAction validate("&Validate");
  QAction stop("&Stop");
  QAction run("&Run");
  QAction search("Command &Palette");
  search.setShortcut(QKeySequence("Ctrl+K"));
  QAction undo("Undo");
  QAction redo("Redo");
  gps::ui::TopBar bar(new QMenuBar,
                      {&undo, &redo, &search, &validate, &stop, &run});

  std::puts("-- the word");
  State s;
  bar.ShowState(s, 0);
  GPS_CHECK(bar.Word().isEmpty());  // an empty canvas
  s.empty = false;
  bar.ShowState(s, 2);
  GPS_CHECK_EQ(bar.Word().toStdString(), "Not validated");
  s.verdict = Verdict::kReady;
  bar.ShowState(s, 1);
  GPS_CHECK_EQ(bar.Word().toStdString(), "✓ Valid · 1 element");
  bar.ShowState(s, 7);
  GPS_CHECK_EQ(bar.Word().toStdString(), "✓ Valid · 7 elements");
  s.verdict = Verdict::kIncomplete;
  bar.ShowState(s, 7);
  GPS_CHECK_EQ(bar.Word().toStdString(), "Not complete");
  s.verdict = Verdict::kProblem;
  bar.ShowState(s, 7);
  GPS_CHECK_EQ(bar.Word().toStdString(), "Problems");
  s.validating = true;
  bar.ShowState(s, 7);
  GPS_CHECK_EQ(bar.Word().toStdString(), "Validating…");
  s.running = true;
  bar.ShowState(s, 7);
  GPS_CHECK_EQ(bar.Word().toStdString(), "● Running");

  std::puts("-- the buttons are the actions");
  QToolButton* button = nullptr;
  for (auto* b : bar.findChildren<QToolButton*>()) {
    if (b->objectName() == "Run") button = b;
  }
  GPS_CHECK(button != nullptr);
  run.setEnabled(false);
  GPS_CHECK(!button->isEnabled());
  run.setEnabled(true);
  int runs = 0;
  QObject::connect(&run, &QAction::triggered, [&runs] { ++runs; });
  button->click();
  GPS_CHECK_EQ(runs, 1);
  int searches = 0;
  QObject::connect(&search, &QAction::triggered, [&searches] { ++searches; });
  for (auto* b : bar.findChildren<QToolButton*>()) {
    if (b->objectName() == "Search") {
      GPS_CHECK(b->text().contains("Ctrl+K"));
      b->click();
    }
  }
  GPS_CHECK_EQ(searches, 1);

  std::puts("-- narrow: Run and the window's buttons stay inside");
  bar.resize(760, 48);
  bar.show();
  QApplication::processEvents();
  int own = 0;
  for (auto* b : bar.findChildren<QToolButton*>()) {
    if (!b->isVisible()) continue;
    GPS_CHECK(b->geometry().right() < bar.width());
    own += b->objectName().startsWith("Window") ? 1 : 0;
  }
  GPS_CHECK_EQ(own, 3);              // minimize, maximize, close
  GPS_CHECK(bar.Word().size() > 0);  // still said, though not shown
  return gps::testing::Finish("topbar_test");
}
