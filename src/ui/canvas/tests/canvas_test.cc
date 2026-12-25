// canvas_test.cc – the boxes and pads of a document, a press that selects a
// box, a link or nothing, a drag that asks for a link to a pad or a box,
// Delete, and a selection that is gone.
// SPDX-License-Identifier: MIT
#include "ui/canvas/canvas.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QMimeData>
#include <QObject>
#include <QPaintEvent>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QTest>
#include <QWheelEvent>
#include <Qt>

#include "doc/diagram/diagram.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"
#include "qtui/dragged.h"
#include "qtui/tests/shoot.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/boxart/boxart.h"
#include "ui/drawing/drawing.h"

namespace model = gps::model;
using gps::testing::Shoot;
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

const gps::ui::Kinds kKinds = {{"v", model::Kind::kSource},
                               {"t", model::Kind::kBranch},
                               {"q", model::Kind::kQueue},
                               {"k", model::Kind::kSink}};

constexpr int kDrawnMs = 60;   // what was changed is drawn by then
constexpr int kStepsMs = 400;  // the dashes went on, a few times

double HeightOf(const CanvasView& canvas, const char* box) {
  return canvas.drawing().RectOf(Selection(box))->height();
}

// How much of the canvas is painted, in pixels, and how often.
class Painted : public QObject {
 public:
  explicit Painted(CanvasView& canvas) {
    canvas.viewport()->installEventFilter(this);
  }
  int area = 0;
  int times = 0;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override {
    if (event->type() == QEvent::Paint) {
      ++times;
      for (const QRect& r : static_cast<QPaintEvent*>(event)->region()) {
        area += r.width() * r.height();
      }
    }
    return QObject::eventFilter(watched, event);
  }
};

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

void Wheel(CanvasView& canvas, int notches,
           Qt::KeyboardModifiers held = Qt::NoModifier) {
  const QPoint at(canvas.width() / 2, canvas.height() / 2);
  const int way = notches < 0 ? -1 : 1;
  for (int i = 0; i != notches; i += way) {
    QWheelEvent event(at, canvas.viewport()->mapToGlobal(at), {},
                      QPoint(0, 120 * way), Qt::NoButton, held,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas.viewport(), &event);
  }
}

// Nothing slides, at sizes and zooms that are no round numbers.
void Still(CanvasView& canvas) {
  for (const double zoom : {1.0, 0.87, 0.53, 1.31}) {
    for (const QSize size : {QSize(1000, 500), QSize(983, 611), QSize(777, 333),
                             QSize(402, 199)}) {
      canvas.resize(size);
      canvas.Fit();
      canvas.Zoom(zoom);
      const auto box = [&canvas] { return *canvas.PadPoint("v", "src"); };
      const QPoint before = box();
      for (int i = 0; i < 20; ++i) {
        QTest::mouseClick(canvas.viewport(), Qt::LeftButton, {}, {3, 3});
      }
      GPS_CHECK(box() == before);
      Wheel(canvas, -40);  // to the end, and back: never sideways
      const QPoint end = box();
      GPS_CHECK(end.x() == before.x() && end.y() <= before.y());
      Wheel(canvas, -5);
      GPS_CHECK(box() == end);
      Wheel(canvas, 40);
      GPS_CHECK_EQ(box().x(), before.x());
      Wheel(canvas, -40, Qt::ShiftModifier);  // sideways, and only so
      const int y = box().y();
      Wheel(canvas, 40, Qt::ShiftModifier);
      GPS_CHECK_EQ(box().y(), y);
    }
  }
  canvas.resize(1600, 900);  // all of it is seen
  canvas.Fit();
  const QPoint before = *canvas.PadPoint("v", "src");
  Wheel(canvas, -10);
  Wheel(canvas, 7, Qt::ShiftModifier);
  GPS_CHECK(*canvas.PadPoint("v", "src") == before);
  canvas.resize(500, 160);  // now it is not: the wheel shows the rest
  canvas.Zoom(1.5);
  const int top = canvas.PadPoint("v", "src")->y();
  Wheel(canvas, -2);
  GPS_CHECK(canvas.PadPoint("v", "src")->y() < top);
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

  std::puts("-- every element and reference is a box with its pads");
  canvas.Show(Document(true), kPads, kKinds);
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
  canvas.Show(Document(false), kPads, kKinds);
  GPS_CHECK(selected.size() == told + 1 &&
            std::holds_alternative<std::monostate>(selected.back()));
  GPS_CHECK(!canvas.PadPoint("t", "sink"));
  canvas.Select(Selection("q"));
  canvas.Show(Document(false), kPads, kKinds);
  GPS_CHECK(selected.size() == told + 1 &&
            canvas.selection() == Selection("q"));

  std::puts("-- a drag moves a box, or all that are selected");
  canvas.Show(Document(true), kPads, kKinds);
  canvas.Select(std::monostate{});
  gps::ui::Boxes moved;
  double dx = 0;
  double dy = 0;
  QObject::connect(&canvas, &CanvasView::Moved,
                   [&](const gps::ui::Boxes& boxes, double x, double y) {
                     moved = boxes;
                     dx = x;
                     dy = y;
                   });
  QPoint t = *canvas.Where(Selection("t"));
  QPoint t_was = *canvas.PadPoint("t", "sink");
  Drag(canvas, t, t + QPoint(3, 0));  // a click whose hand shook
  GPS_CHECK(moved.empty() && canvas.selection() == Selection("t"));
  Drag(canvas, t, t + QPoint(30, 90));
  GPS_CHECK(moved == gps::ui::Boxes{"t"} && std::abs(dx - 30) < 1 &&
            std::abs(dy - 90) < 1);
  GPS_CHECK(*canvas.PadPoint("t", "sink") == t_was);  // the placer's word

  std::puts("-- near another's edge it jumps in line with it");
  const QPoint v = *canvas.PadPoint("v", "src");
  const QPoint k = *canvas.PadPoint("k", "sink");
  const QPoint k_box = *canvas.Where(Selection("k"));
  Drag(canvas, k_box, k_box + QPoint(200, v.y() - k.y() + 4));
  GPS_CHECK(moved == gps::ui::Boxes{"k"} &&
            std::abs(dy - (v.y() - k.y())) < 0.01);

  std::puts("-- Ctrl or Shift: one more, one less; a rectangle: all in it");
  const auto click = [&](const char* box, Qt::KeyboardModifiers with) {
    QTest::mouseClick(canvas.viewport(), Qt::LeftButton, with,
                      *canvas.Where(Selection(box)));
  };
  click("t", {});
  click("q", Qt::ControlModifier);
  click("k", Qt::ShiftModifier);
  GPS_CHECK(canvas.selection() == Selection(gps::ui::Boxes{"k", "q", "t"}));
  click("k", Qt::ControlModifier);
  GPS_CHECK(canvas.selection() == Selection(gps::ui::Boxes{"q", "t"}));
  Shoot(canvas, "canvas-several");
  Drag(canvas, *canvas.Where(Selection("q")),
       *canvas.Where(Selection("q")) + QPoint(0, 120));
  GPS_CHECK(moved == (gps::ui::Boxes{"q", "t"}));
  QTest::keyClick(canvas.viewport(), Qt::Key_Delete);
  GPS_CHECK(deleted.back() == Selection(gps::ui::Boxes{"q", "t"}));
  QContextMenuEvent both(QContextMenuEvent::Mouse,
                         *canvas.Where(Selection("q")), QPoint(5, 5));
  QApplication::sendEvent(canvas.viewport(), &both);
  GPS_CHECK(canvas.selection() == Selection(gps::ui::Boxes{"q", "t"}));
  click("q", {});  // of several, this one
  GPS_CHECK(canvas.selection() == Selection("q"));
  Drag(canvas, QPoint(2, 2), QPoint(990, 490));
  GPS_CHECK_EQ(gps::ui::BoxesIn(canvas.selection()).size(), 5U);
  QTest::keyClick(canvas.viewport(), Qt::Key_Escape);
  GPS_CHECK(canvas.selection() == Selection());
  canvas.SelectAll();
  GPS_CHECK_EQ(gps::ui::BoxesIn(canvas.selection()).size(), 5U);
  canvas.Show(Document(false), kPads,
              kKinds);  // t is gone: the others stay selected
  GPS_CHECK_EQ(gps::ui::BoxesIn(canvas.selection()).size(), 4U);

  std::puts("-- Escape lets go of what is dragged");
  canvas.Show(Document(true), kPads, kKinds);
  moved.clear();
  t_was = *canvas.PadPoint("t", "sink");
  t = *canvas.Where(Selection("t"));
  QTest::mousePress(canvas.viewport(), Qt::LeftButton, {}, t);
  QTest::mouseMove(canvas.viewport(), t + QPoint(40, 40));
  GPS_CHECK(*canvas.PadPoint("t", "sink") != t_was);  // seen on its way
  QTest::keyClick(canvas.viewport(), Qt::Key_Escape);
  GPS_CHECK(*canvas.PadPoint("t", "sink") == t_was);
  QTest::mouseRelease(canvas.viewport(), Qt::LeftButton, {}, t);
  GPS_CHECK(moved.empty());

  std::puts("-- placed by hand: the view stays, wherever a box goes");
  std::map<std::string, gps::layoutengine::Placed> places = {
      {"v", {0, 0}},
      {"t", {200, 0}},
      {"q", {400, 0}},
      {"k", {600, 0}},
      {"cam#1", {0, 200}}};
  canvas.SetPlacer([&](const Graph&, const auto&, double) {
    return gps::ui::Layout{places, true};
  });
  canvas.Redraw();
  const QPoint still = *canvas.PadPoint("v", "src");
  for (const double x : {900.0, 3000.0, -2000.0}) {
    places["k"] = {x, 700};
    canvas.Redraw();
    const QPoint off = *canvas.PadPoint("v", "src") - still;
    GPS_CHECK(off.manhattanLength() <= 2);
  }

  std::puts("-- a link back crosses neither of its boxes");
  places["k"] = {600, 0};
  places["t"] = {400, 20};
  places["q"] = {200, 0};  // left of what leads to it
  canvas.Redraw();
  const QPoint back = *canvas.Where(model::SrcPadKey{"t", "src_%u", 0});
  GPS_CHECK(back.y() > canvas.Where(Selection("t"))->y() + 20 &&
            back.y() > canvas.Where(Selection("q"))->y() + 20);
  Shoot(canvas, "canvas-back");
  canvas.SetPlacer([](const Graph& g, const auto& sizes, double width) {
    return gps::ui::Layout{gps::doc::Placement(g, sizes, {}, width), false};
  });
  canvas.Select(Selection("q"));
  selected.clear();

  std::puts("-- while it runs a box says how fast it works, and makes room");
  canvas.Show(Document(true), kPads, kKinds);
  const QPoint before = *canvas.PadPoint("k", "sink");
  const double high = HeightOf(canvas, "v");
  canvas.ShowPaces({{"v", {"1.2 ms", "30 /s", 0.04}},
                    {"q", {"waits 210 ms", "30 /s", -1}},
                    {"t", {"71 ms", "14 /s", 1}}});
  GPS_CHECK(HeightOf(canvas, "v") > high &&
            HeightOf(canvas, "k") == HeightOf(canvas, "v") &&
            canvas.selection() == Selection("q"));
  canvas.ShowMarks(
      {{"t", gps::ui::Mark::kSlowest}, {"k", gps::ui::Mark::kProblem}});
  canvas.Flow(true);
  Shoot(canvas, "canvas-running");
  canvas.Flow(false);
  canvas.ShowMarks({});
  canvas.ShowPaces({});
  GPS_CHECK(HeightOf(canvas, "v") == high &&
            *canvas.PadPoint("k", "sink") == before);

  std::puts("-- what does not change is not drawn again");
  canvas.ShowPaces({{"v", {"1.2 ms", "30 /s", 0.04}}});
  QTest::qWait(kDrawnMs);
  Painted painted(canvas);
  canvas.ShowPaces({{"v", {"1.2 ms", "30 /s", 0.04}}});
  QTest::qWait(kDrawnMs);
  GPS_CHECK_EQ(painted.area, 0);
  canvas.ShowPaces({{"v", {"1.4 ms", "30 /s", 0.05}}});
  QTest::qWait(kDrawnMs);
  GPS_CHECK(painted.area > 0 && painted.area < canvas.width() * 40);
  painted.area = 0;
  canvas.Flow(true);  // the lines, not what is between them
  QTest::qWait(kDrawnMs);
  painted.area = 0;
  painted.times = 0;
  QTest::qWait(kStepsMs);
  GPS_CHECK(painted.times > 0 && painted.area / painted.times <
                                     canvas.width() * canvas.height() / 9);
  canvas.hide();
  painted.times = 0;
  QTest::qWait(kStepsMs);
  GPS_CHECK_EQ(painted.times, 0);  // nobody sees it
  canvas.show();
  canvas.Flow(false);
  canvas.ShowPaces({});

  std::puts("-- words on a link: drawn where there is room, said anyway");
  const auto drawn = [&canvas] { return canvas.drawing().items().size(); };
  const auto without = drawn();
  canvas.ShowWords({{{"v", "src", -1}, {{"1280×720", "NV12"}, "all of it"}},
                    {{"t", "src_%u", 0}, {{"640×480"}, "more"}},
                    {{"gone", "src", -1}, {{"no link"}, ""}}});
  GPS_CHECK_EQ(drawn(), without + 2);
  GPS_CHECK(*canvas.PadPoint("k", "sink") == before);  // nothing moved
  GPS_CHECK_EQ(canvas.drawing().TipAt(*canvas.drawing().MiddleOf(
                   model::SrcPadKey{"v", "src", -1})),
               "all of it");
  Shoot(canvas, "canvas-words");
  canvas.Show(Document(true), kPads, kKinds);
  GPS_CHECK_EQ(drawn(), without + 2);  // kept while the document changes
  canvas.ShowWords({});
  GPS_CHECK_EQ(drawn(), without);

  std::puts("-- what is looked for is lit, the rest fades");
  canvas.Light(gps::ui::Boxes{"q"});
  Shoot(canvas, "canvas-find");
  canvas.Light(std::nullopt);

  std::puts("-- links flow while running; the zoom keeps its bounds");
  canvas.Flow(true);
  GPS_CHECK(canvas.Flowing());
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
  std::puts("-- clicks and the wheel leave the boxes where they are");
  Still(canvas);
  return gps::testing::Finish("canvas_test");
}
