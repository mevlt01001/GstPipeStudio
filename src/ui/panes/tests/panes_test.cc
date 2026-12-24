// panes_test.cc – the problems with the way to each, the log's lines and how a
// run ended, the live numbers with the one drawn over time.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include <QApplication>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QString>
#include <QTableWidget>
#include <QTest>
#include <QWidget>
#include <Qt>

#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "qtui/tests/shoot.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/panes/livepane.h"
#include "ui/panes/logpane.h"
#include "ui/panes/problemspane.h"

namespace engine = gps::engine;
using gps::doc::Metric;
using gps::testing::Contains;
using gps::testing::Shoot;
using gps::ui::LivePane;
using gps::ui::LogPane;
using gps::ui::ProblemsPane;

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);

  std::puts("-- no problem: it says so, in the caller's words");
  ProblemsPane problems;
  problems.resize(800, 220);
  problems.show();
  problems.Show({}, "Not checked yet: press Check.");
  GPS_CHECK(problems.shown().empty());
  GPS_CHECK(problems.findChildren<QFrame*>("Problem").empty());

  std::puts("-- a problem: where, what, and a press leads there");
  std::vector<std::string> clicked;
  QObject::connect(&problems, &ProblemsPane::ElementClicked,
                   [&](const std::string& e) { clicked.push_back(e); });
  problems.Show({{"dec", "It has no decoder for this.", "Add one.", true},
                 {"", "Two of them are not linked.", "", false}});
  Shoot(problems, "panes-problems");
  const auto rows = problems.findChildren<QFrame*>("Problem");
  GPS_CHECK_EQ(rows.size(), 2);
  QTest::mouseClick(rows[0], Qt::LeftButton);
  QTest::mouseClick(rows[1], Qt::LeftButton);  // it is of no element
  GPS_CHECK(clicked == std::vector<std::string>{"dec"});

  std::puts("-- a way out does what it says, also when its row goes with it");
  int put_right = 0;
  problems.List({{true,
                  "Line 3",
                  "What is addd?",
                  "",
                  {{"Change to add",
                    [&] {
                      ++put_right;
                      problems.List({}, "None");
                    }}}}},
                "None");
  problems.findChild<QPushButton*>()->click();
  QTest::qWait(1);
  GPS_CHECK_EQ(put_right, 1);
  GPS_CHECK(problems.shown().empty());

  std::puts("-- the log: lines, then how the run ended");
  LogPane log;
  log.Append("Setting pipeline to PLAYING");
  engine::RunResult stopped;
  stopped.end = engine::RunResult::End::kInterrupted;
  stopped.ms = 2500;
  log.Finished(stopped);
  GPS_CHECK(Contains(log.text(), "Setting pipeline to PLAYING\n"));
  GPS_CHECK(Contains(log.text(), "Stopped after 2.5 s"));
  engine::RunResult error;
  error.element = "sink";
  error.message = "no display";
  log.Finished(error);
  GPS_CHECK(Contains(log.text(), "sink: no display"));
  log.Clear();
  GPS_CHECK(log.text().empty());

  std::puts("-- live: a row an element, only the numbers somebody knows");
  LivePane live;
  live.resize(1000, 236);
  live.show();
  GPS_CHECK_EQ(live.rows(), 0);
  gps::doc::Trend trend;
  for (int i = 1; i <= 40; ++i) {
    engine::ElementMetrics a;
    a.element = "camera";
    a.processing_ms = 1 + ((i % 7) * 0.3);
    a.output_buffers = 7;
    engine::ElementMetrics b;
    b.element = "find-people";
    b.processing_ms = 33 + (i % 5);
    b.output_buffers = 7;
    b.drop_rate_percent = 0;
    trend.Add(engine::MetricsSample{250.0 * i, {a, b}});
  }
  live.Show(trend);
  GPS_CHECK_EQ(live.rows(), 2);
  auto* table = live.findChild<QTableWidget*>();
  const auto column = [table](const char* title) {
    for (int i = 0; i < table->columnCount(); ++i) {
      if (table->horizontalHeaderItem(i)->text().startsWith(title)) return i;
    }
    return -1;
  };
  const auto cell = [&](int row, const char* title) {
    const int at = column(title);
    return at < 0 || table->isColumnHidden(at)
               ? std::string("no such column")
               : table->item(row, at)->text().toStdString();
  };
  GPS_CHECK_EQ(cell(0, "Out"), "28 /s");
  GPS_CHECK_EQ(cell(1, "Works for"), "33 ms");
  GPS_CHECK_EQ(cell(0, "Late by"), "no such column");  // nobody knows it

  std::puts("-- a press on a number's name draws it over time");
  GPS_CHECK(live.Watched() == Metric::kProcessing);
  emit table->horizontalHeader()->sectionClicked(column("Out"));
  GPS_CHECK(live.Watched() == Metric::kOutputRate);
  live.Watch(Metric::kProcessing);
  live.Highlight("find-people");
  std::vector<std::string> gone_to;
  QObject::connect(&live, &LivePane::ElementClicked,
                   [&](const std::string& e) { gone_to.push_back(e); });
  emit table->cellDoubleClicked(1, 1);
  GPS_CHECK(gone_to == std::vector<std::string>{"find-people"});

  std::puts("-- how it goes is said above the numbers, with what helps");
  using gps::engine::Explanation;
  int wanted = 0;
  QObject::connect(&live, &LivePane::WayWanted, [&] { ++wanted; });
  live.Explain(Explanation{Explanation::Kind::kTrouble,
                           "find-people",
                           "find-people cannot keep up.",
                           "Give it a thread of its own.",
                           {}},
               "Put queue behind camera and Run Again");
  auto* box = live.findChild<QFrame*>("Trouble");
  GPS_CHECK(box != nullptr && box->isVisible());
  auto* way = box->findChild<QPushButton*>();
  GPS_CHECK(way->isVisible());
  way->click();
  GPS_CHECK_EQ(wanted, 1);
  Shoot(live, "panes-live");
  live.Explain(
      Explanation{Explanation::Kind::kFine, "", "It keeps up.", "", {}}, "");
  GPS_CHECK(box->objectName() == "Goes" && !way->isVisible());
  live.Explain(std::nullopt, "");
  GPS_CHECK(!box->isVisible());
  live.Clear();
  GPS_CHECK_EQ(live.rows(), 0);
  return gps::testing::Finish("panes_test");
}
