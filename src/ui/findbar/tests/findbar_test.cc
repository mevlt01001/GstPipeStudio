// findbar_test.cc – what is typed is counted, Enter goes through what fits,
// Esc ends it.
// SPDX-License-Identifier: MIT
#include "ui/findbar/findbar.h"

#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QTest>
#include <QToolButton>
#include <Qt>

#include "model/graph/graph.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/canvas/canvas.h"
#include "ui/drawing/drawing.h"

using gps::model::Graph;
using gps::ui::CanvasView;
using gps::ui::FindBar;
using gps::ui::Selection;

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  Graph graph;
  graph.Add(Graph::Element{"cam", "v4l2src", "", {}, {}, {}});
  graph.Add(Graph::Element{"small", "videoscale", "", {}, {}, {}});
  graph.Add(Graph::Element{"large", "videoscale", "", {}, {}, {}});
  CanvasView canvas;
  canvas.resize(600, 400);
  canvas.show();
  canvas.Show(graph, {}, {});
  FindBar bar(&canvas, [&]() -> const Graph& { return graph; });
  int turned = 0;
  int closed = 0;
  QObject::connect(&bar, &FindBar::Turned, [&] { ++turned; });
  QObject::connect(&bar, &FindBar::Closed, [&] { ++closed; });

  bar.Open();
  auto* line = bar.findChild<QLineEdit*>();
  const auto* count = bar.findChild<QLabel*>();
  GPS_CHECK(bar.isVisible() && count->text().isEmpty());
  QTest::keyClicks(line, "scale");
  GPS_CHECK_EQ(count->text().toStdString(), "2 found");
  GPS_CHECK(canvas.selection() == Selection());  // only shown, so far

  QTest::keyClick(line, Qt::Key_Return);
  GPS_CHECK(canvas.selection() == Selection("small"));
  GPS_CHECK_EQ(count->text().toStdString(), "1 of 2");
  QTest::keyClick(line, Qt::Key_Return);
  GPS_CHECK(canvas.selection() == Selection("large"));
  QTest::keyClick(line, Qt::Key_Return);  // round
  GPS_CHECK(canvas.selection() == Selection("small"));
  QTest::keyClick(line, Qt::Key_Return, Qt::ShiftModifier);
  GPS_CHECK(canvas.selection() == Selection("large") && turned == 4);

  // The document changed under it.
  graph.Add(Graph::Element{"third", "videoscale", "", {}, {}, {}});
  canvas.Show(graph, {}, {});
  bar.Again();
  GPS_CHECK_EQ(count->text().toStdString(), "2 of 3");

  line->setText("nothing such");
  GPS_CHECK_EQ(count->text().toStdString(), "none");
  QTest::keyClick(line, Qt::Key_Return);
  GPS_CHECK_EQ(turned, 4);
  QTest::keyClick(line, Qt::Key_Escape);
  GPS_CHECK(bar.isHidden() && closed == 1);
  return gps::testing::Finish("findbar_test");
}
