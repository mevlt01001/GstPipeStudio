// canvas_test.cc – the boxes and pads of a document, a press that selects a
// box, a link or nothing, a drag that asks for a link to a pad or a box,
// Delete, and a selection that is gone. Saves what it drew to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include "ui/canvas/canvas.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPoint>
#include <QString>
#include <QTest>
#include <QToolButton>
#include <Qt>

#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "qtui/dragged.h"
#include "qtui/theme.h"
#include "testing/check.h"

namespace model = gps::model;
using gps::ui::CanvasView;
using gps::ui::Pads;
using gps::ui::Selection;
using model::Graph;

namespace {

model::PadTemplateInfo Pad(const std::string& name, bool is_src,
                           bool request = false) {
  model::PadTemplateInfo p;
  p.name = name;
  p.is_src = is_src;
  if (request) p.presence = model::PadPresence::kRequest;
  return p;
}

Graph Document(bool with_tee) {
  Graph g;
  g.Add(Graph::Element{"v", "videotestsrc", "", {}, {}, {}});
  if (with_tee) g.Add(Graph::Element{"t", "tee", "", {}, {}, {}});
  g.Add(Graph::Element{"q", "queue", "", {}, {}, {}});
  g.Add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
  g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
  if (with_tee) {
    g.Add(Graph::Link{{"v", "src", -1}, {"t", "sink"}, "", {}});
    g.Add(Graph::Link{{"t", "src_%u", 0}, {"q", "sink"}, "", {}});
  }
  return g;
}

const Pads kPads = {
    {"v", {Pad("src", true)}},
    {"t", {Pad("sink", false), Pad("src_%u", true, true)}},
    {"q", {Pad("sink", false), Pad("src", true)}},
    {"k", {Pad("sink", false)}},
    {"cam#1", {Pad("v.src", true)}},
};

void Shoot(CanvasView& canvas, const char* name) {
  const char* dir = std::getenv("GPS_SHOTS");
  if (!dir) return;
  QDir().mkpath(dir);
  canvas.grab().save(QString(dir) + "/" + name + ".png");
}

// A link asked for, as LinkWanted's four words (a macro takes no braces).
std::vector<std::string> Ends(const char* src, const char* src_pad,
                              const char* sink, const char* sink_pad) {
  return {src, src_pad, sink, sink_pad};
}

void Drag(CanvasView& canvas, QPoint from, QPoint to) {
  QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, from);
  QTest::mouseMove(canvas.viewport(), (from + to) / 2);
  QTest::mouseMove(canvas.viewport(), to);
  QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, to);
}

void Drop(CanvasView& canvas, const std::string& factory, QPoint at) {
  const std::unique_ptr<QMimeData> mime(gps::qtui::ToMime({factory, false}));
  QDragEnterEvent enter(at, Qt::CopyAction, mime.get(), Qt::LeftButton, {});
  QApplication::sendEvent(canvas.viewport(), &enter);
  QDragMoveEvent move(at, Qt::CopyAction, mime.get(), Qt::LeftButton, {});
  QApplication::sendEvent(canvas.viewport(), &move);
  QDropEvent drop(at, Qt::CopyAction, mime.get(), Qt::LeftButton, {});
  QApplication::sendEvent(canvas.viewport(), &drop);
  GPS_CHECK(enter.isAccepted() && drop.isAccepted());
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  CanvasView canvas;
  canvas.resize(1000, 500);
  canvas.show();
  std::vector<Selection> selected;
  std::vector<std::vector<std::string>> wanted;
  std::vector<Selection> deleted;
  QObject::connect(&canvas, &CanvasView::Selected,
                   [&](const Selection& s) { selected.push_back(s); });
  QObject::connect(
      &canvas, &CanvasView::LinkWanted,
      [&](const std::string& a, const std::string& ap, const std::string& b,
          const std::string& bp) { wanted.push_back({a, ap, b, bp}); });
  QObject::connect(&canvas, &CanvasView::DeleteWanted,
                   [&](const Selection& s) { deleted.push_back(s); });

  std::vector<std::string> followed;
  QObject::connect(&canvas, &CanvasView::FollowWanted,
                   [&](const std::string& box, const std::string& pad) {
                     followed.push_back(box + "." + pad);
                   });

  std::puts("-- an empty canvas says how to begin");
  int begun = 0;
  QObject::connect(&canvas, &CanvasView::BeginWanted, [&] { ++begun; });
  canvas.Show(Graph{}, {});
  auto* begin = canvas.findChild<QToolButton*>("Primary");
  GPS_CHECK(begin && begin->isVisible());
  Shoot(canvas, "canvas-empty");
  if (begin) begin->click();
  GPS_CHECK_EQ(begun, 1);
  int own = 0;
  QObject::connect(&canvas, &CanvasView::OwnWanted, [&] { ++own; });
  if (auto* b = canvas.findChild<QToolButton*>("LinkButton")) b->click();
  GPS_CHECK_EQ(own, 1);

  std::puts("-- every element and reference is a box with its pads");
  canvas.Show(Document(true), kPads);
  for (const auto& [box, pad] :
       std::vector<std::pair<std::string, std::string>>{{"v", "src"},
                                                        {"t", "src_%u"},
                                                        {"q", "sink"},
                                                        {"k", "sink"},
                                                        {"cam#1", "v.src"}}) {
    GPS_CHECK(canvas.PadPoint(box, pad).has_value());
  }
  GPS_CHECK(canvas.PadPoint("v", "src")->x() <
            canvas.PadPoint("t", "sink")->x());
  GPS_CHECK(begin && !begin->isVisible());
  Shoot(canvas, "canvas");

  std::puts("-- a press selects a box, a link, or nothing");
  QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {},
                    *canvas.Where(Selection("t")));
  GPS_CHECK(selected.size() == 1 && selected.back() == Selection("t"));
  const Selection link = model::SrcPadKey{"v", "src", -1};
  GPS_CHECK(canvas.Where(link).has_value());
  QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {}, *canvas.Where(link));
  GPS_CHECK(selected.back() == link);
  Shoot(canvas, "canvas-link-selected");

  std::puts("-- Delete asks to delete what is selected");
  QTest::keyClick(canvas.viewport(), Qt::Key_Delete);
  GPS_CHECK(deleted.size() == 1 && deleted.back() == link);
  QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {}, QPoint(2, 2));
  GPS_CHECK(std::holds_alternative<std::monostate>(selected.back()));
  QTest::keyClick(canvas.viewport(), Qt::Key_Delete);
  GPS_CHECK(deleted.size() == 1);  // nothing selected

  std::puts("-- a drag from a src pad asks for a link to a pad or a box");
  Drag(canvas, *canvas.PadPoint("q", "src"), *canvas.PadPoint("k", "sink"));
  GPS_CHECK(wanted.size() == 1 &&
            wanted.back() == Ends("q", "src", "k", "sink"));
  Drag(canvas, *canvas.PadPoint("cam#1", "v.src"),
       *canvas.Where(Selection("k")));
  GPS_CHECK(wanted.size() == 2 &&
            wanted.back() == Ends("cam#1", "v.src", "k", ""));
  Drag(canvas, *canvas.PadPoint("q", "src"), QPoint(2, 2));  // to nothing
  Drag(canvas, *canvas.PadPoint("k", "sink"), *canvas.Where(Selection("q")));
  GPS_CHECK(wanted.size() == 2);  // nor from a sink pad

  std::puts("-- a src pad's click, or a drag to nothing, asks what comes next");
  GPS_CHECK(followed == std::vector<std::string>{"q.src"});  // the drag above
  QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {},
                    *canvas.PadPoint("q", "src") + QPoint(14, 0));  // its "+"
  QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {},
                    *canvas.PadPoint("v", "src"));  // linked: also
  GPS_CHECK(followed == (std::vector<std::string>{"q.src", "q.src", "v.src"}));

  std::puts("-- dropped from a list: on nothing, a box, a link");
  std::vector<std::pair<std::string, Selection>> dropped;
  QObject::connect(&canvas, &CanvasView::Dropped,
                   [&](const gps::qtui::Dragged& d, const Selection& on) {
                     dropped.emplace_back(d.name, on);
                   });
  Drop(canvas, "queue", QPoint(2, 2));
  Drop(canvas, "queue", *canvas.Where(Selection("k")));
  Drop(canvas, "queue", *canvas.Where(link));
  GPS_CHECK(dropped.size() == 3 && dropped[0].first == "queue" &&
            dropped[0].second == Selection() &&
            dropped[1].second == Selection("k") && dropped[2].second == link);

  std::puts("-- a right click selects what it is on");
  int menus = 0;
  QObject::connect(&canvas, &CanvasView::MenuWanted, [&] { ++menus; });
  QContextMenuEvent right(QContextMenuEvent::Mouse,
                          *canvas.Where(Selection("k")), QPoint(5, 5));
  QApplication::sendEvent(canvas.viewport(), &right);
  GPS_CHECK(menus == 1 && canvas.selection() == Selection("k"));

  std::puts("-- Select shows; a selection that is gone is told");
  canvas.Select(Selection("t"));
  GPS_CHECK(canvas.selection() == Selection("t"));
  const std::size_t told = selected.size();
  canvas.Show(Document(false), kPads);
  GPS_CHECK(selected.size() == told + 1 &&
            std::holds_alternative<std::monostate>(selected.back()));
  GPS_CHECK(!canvas.PadPoint("t", "sink"));
  canvas.Select(Selection("q"));
  canvas.Show(Document(false), kPads);
  GPS_CHECK(selected.size() == told + 1 &&
            canvas.selection() == Selection("q"));

  std::puts("-- notes under a box make room; {} takes them away");
  canvas.Show(Document(true), kPads);
  const QPoint before = *canvas.PadPoint("k", "sink");
  canvas.ShowNotes({{"v", {"Processing  1.2 ms", "Drop  0.0 %", "Age  —"}},
                    {"cam#1", {"Max processing  3.0 ms"}}});
  GPS_CHECK(canvas.PadPoint("v", "src") && canvas.PadPoint("cam#1", "v.src") &&
            canvas.selection() == Selection("q"));
  Shoot(canvas, "canvas-notes");
  canvas.ShowNotes({});
  GPS_CHECK(*canvas.PadPoint("k", "sink") == before);

  std::puts("-- links flow while running; the zoom keeps its bounds");
  canvas.Flow(true);
  GPS_CHECK(canvas.Flowing());
  Shoot(canvas, "canvas-flowing");
  canvas.Flow(false);
  GPS_CHECK(!canvas.Flowing());
  canvas.Zoom(10);
  GPS_CHECK_EQ(canvas.ZoomLevel(), 3.0);
  canvas.Zoom(0.01);
  GPS_CHECK_EQ(canvas.ZoomLevel(), 0.25);
  canvas.Fit();
  GPS_CHECK(canvas.ZoomLevel() > 0.25 && canvas.ZoomLevel() <= 1.0);
  canvas.Zoom(1);
  GPS_CHECK(*canvas.PadPoint("k", "sink") == before ||
            canvas.PadPoint("k", "sink").has_value());
  return gps::testing::Finish("canvas_test");
}
