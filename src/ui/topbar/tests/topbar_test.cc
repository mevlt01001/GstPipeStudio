// topbar_test.cc – the bar's word for each state, and buttons that follow their
// actions.
// SPDX-License-Identifier: MIT
#include "ui/topbar/topbar.h"

#include <cstdio>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QKeySequence>
#include <QMenuBar>
#include <QObject>
#include <QToolButton>

#include "doc/standing/standing.h"
#include "qtui/theme.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  using gps::doc::Tone;
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  QAction check("&Check");
  QAction stop("&Stop");
  QAction run("&Run");
  QAction search("Command &Palette");
  search.setShortcut(QKeySequence("Ctrl+K"));
  QAction undo("Undo");
  QAction redo("Redo");
  gps::ui::TopBar bar(new QMenuBar,
                      {&undo, &redo, &search, &check, &stop, &run});
  bar.resize(1280, 48);
  bar.show();
  const auto named = [&bar](const char* name) {
    return bar.findChild<QAbstractButton*>(name);
  };

  std::puts("-- the word; Stop stands where Run does");
  bar.ShowStanding({}, false);
  GPS_CHECK(bar.Word().isEmpty() && !named("Word")->isVisible());
  bar.ShowStanding({Tone::kGood, "Checked", "Ready to run."}, false);
  GPS_CHECK_EQ(bar.Word().toStdString(), "Checked");
  GPS_CHECK(named("Word")->isVisible());
  GPS_CHECK(named("Run")->isVisible() && !named("Stop")->isVisible());
  bar.ShowStanding({Tone::kLive, "Running 0:42", "Playing."}, true);
  GPS_CHECK(!named("Run")->isVisible() && named("Stop")->isVisible());
  int asked = 0;
  QObject::connect(&bar, &gps::ui::TopBar::WordPressed, [&asked] { ++asked; });
  named("Word")->click();
  GPS_CHECK_EQ(asked, 1);
  bar.ShowStanding({Tone::kGood, "Checked", ""}, false);

  std::puts("-- Check stands out when it is what comes next");
  bar.ShowStanding({Tone::kQuiet, "Not checked", "", false, true}, false);
  GPS_CHECK(named("Primary") && named("Primary")->text() == "Check");
  bar.ShowStanding({Tone::kGood, "Checked", ""}, false);
  GPS_CHECK(named("Check") && !named("Primary"));

  std::puts("-- the buttons are the actions");
  QAbstractButton* button = named("Run");
  run.setEnabled(false);
  GPS_CHECK(!button->isEnabled());
  run.setEnabled(true);
  int runs = 0;
  QObject::connect(&run, &QAction::triggered, [&runs] { ++runs; });
  button->click();
  GPS_CHECK_EQ(runs, 1);
  int searches = 0;
  QObject::connect(&search, &QAction::triggered, [&searches] { ++searches; });
  named("Search")->click();
  GPS_CHECK_EQ(searches, 1);

  std::puts("-- narrow: Run and the window's buttons stay inside");
  bar.resize(760, 48);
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
