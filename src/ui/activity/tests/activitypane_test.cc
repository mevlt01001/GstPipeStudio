// activitypane_test.cc – ui.activity: what was done is listed, and the list
// keeps up while it is seen.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <vector>

#include <QApplication>
#include <QLabel>
#include <QListWidget>
#include <QTest>

#include "ai/audit/audit.h"
#include "testing/check.h"
#include "ui/activity/activity.h"

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  using gps::ai::Done;
  std::vector<Done> done;
  int asked = 0;
  gps::ui::ActivityPane pane([&] {
    ++asked;
    return done;
  });
  const auto* note = pane.findChild<QLabel*>();

  std::puts("-- nothing yet: what to do");
  GPS_CHECK(asked == 0);  // not read before it is seen
  pane.show();
  GPS_CHECK(asked == 1 && !pane.list().isVisible());
  GPS_CHECK(note && note->text().contains("Settings"));

  std::puts("-- what was done, as a sentence, with who did it");
  done = {{.at = 1700000060,
           .who = "claude-code",
           .told = "added queue_1",
           .ok = true,
           .in_window = true},
          {.at = 1700000000,
           .who = "",
           .told = "could not build the element",
           .ok = false,
           .in_window = false}};
  pane.Look();
  GPS_CHECK(pane.list().isVisible() && pane.list().count() == 2);
  GPS_CHECK(pane.list().item(0)->text() == "Added queue_1");
  GPS_CHECK(pane.list().item(0)->toolTip().contains("claude-code") &&
            pane.list().item(0)->toolTip().contains("In this window"));
  GPS_CHECK(pane.list().item(1)->toolTip().contains("An AI client"));

  std::puts("-- the same: the list is not made again; hidden: not read");
  const auto* first = pane.list().item(0);
  pane.Look();
  GPS_CHECK(pane.list().item(0) == first);
  done.erase(done.begin());
  GPS_CHECK(QTest::qWaitFor([&] { return pane.list().count() == 1; }, 5000));
  pane.hide();
  const int before = asked;
  QTest::qWait(2300);
  GPS_CHECK(asked == before);
  return gps::testing::Finish("activitypane_test");
}
