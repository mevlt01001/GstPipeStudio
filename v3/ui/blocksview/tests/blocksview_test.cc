// blocksview_test.cc – blocks chosen, written in, dropped, moved and taken,
// by the mouse and the keys.
// SPDX-License-Identifier: MIT
#include "ui/blocksview/blocksview.h"

#include <cstdio>
#include <string>

#include <QApplication>
#include <QByteArray>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QTest>
#include <Qt>

#include "forge/blocks/blocks.h"
#include "forge/script/script.h"
#include "forge/spec/spec.h"
#include "json/json.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/blocksview/blockpalette.h"

namespace {

using gps::testing::Contains;
using gps::ui::BlockPalette;
using gps::ui::BlocksView;

QPoint Middle(const BlocksView& view, const std::string& pointer) {
  const auto rect = view.RectOf(pointer);
  GPS_CHECK(rect.has_value());
  return rect ? rect->center().toPoint() : QPoint();
}

void Drop(BlocksView& view, const char* format, const std::string& what,
          QPointF at) {
  QMimeData data;
  data.setData(format, QByteArray::fromStdString(what));
  // Qt drops only on what took the drag first.
  QDragEnterEvent enter(at.toPoint(), Qt::CopyAction | Qt::MoveAction, &data,
                        Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&view, &enter);
  QDragMoveEvent move(at.toPoint(), Qt::CopyAction | Qt::MoveAction, &data,
                      Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&view, &move);
  QDropEvent event(at, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton,
                   Qt::NoModifier);
  QApplication::sendEvent(&view, &event);
}

// The palette's entry a script word has.
std::string Entry(const gps::forge::Spec& spec, const std::string& script) {
  const auto all = gps::json::Parse(gps::forge::PaletteOf(spec));
  for (const auto& entry : all->items) {
    if (entry.Find("script")->text == script) {
      return gps::json::Writer().value(entry).str();
    }
  }
  GPS_CHECK(!"no such word");
  return "{}";
}

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  const gps::forge::Spec spec = [] {
    gps::forge::Spec s = gps::forge::Starter(
        "tint", "Tint", gps::forge::Archetype::kVideoFilter);
    gps::forge::Property amount;
    amount.name = "amount";
    amount.max = "255";
    s.properties.push_back(amount);
    return s;
  }();
  std::string script =
      "on frame(f):\n    # warmer: only the red channel\n"
      "    for p in f.pixels():\n"
      "        p.r = clamp(p.r + amount, 0, 255)\n"
      "    if amount > 200:\n        log(\"strong tint\", amount)\n"
      "    cpp:\n        int64_t kept = 0;\n";
  BlocksView view;
  std::string refused;
  int line = 0;
  QObject::connect(&view, &BlocksView::Changed, [&](const std::string& now) {
    script = now;
    view.Show(gps::forge::BlocksOf(spec, script).json);
  });
  QObject::connect(&view, &BlocksView::Refused,
                   [&](const std::string& why) { refused = why; });
  QObject::connect(&view, &BlocksView::LineChosen, [&](int l) { line = l; });
  view.Show(gps::forge::BlocksOf(spec, script).json);
  view.resize(720, 520);
  view.show();

  std::puts("-- a click chooses a block; its script line is told");
  const std::string set = "/hooks/0/body/1/body/0";
  const auto rect = view.RectOf(set);
  GPS_CHECK(rect.has_value());
  QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier,
                    rect->topLeft().toPoint() + QPoint(5, 5));
  GPS_CHECK_EQ(line, 4);
  view.grab().save(QString(qEnvironmentVariable("GPS_SHOTS")) + "/blocks.png");

  std::puts("-- a click in a white field writes there; what is no value stays");
  QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier,
                    Middle(view, set + "/value/args/2"));
  auto* edit = view.findChild<QLineEdit*>("SlotEdit");
  GPS_CHECK(edit != nullptr && edit->text() == "255");
  edit->setText("200 + 5");
  QTest::keyClick(edit, Qt::Key_Return);
  GPS_CHECK(Contains(script, "clamp(p.r + amount, 0, 200 + 5)"));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier,
                    Middle(view, set + "/value/args/1"));
  edit = view.findChild<QLineEdit*>("SlotEdit");
  edit->setText("1 +");
  QTest::keyClick(edit, Qt::Key_Return);
  GPS_CHECK(Contains(refused, "is not a value"));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

  std::puts("-- C++ is written in lines; Escape leaves it");
  QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier,
                    Middle(view, "/hooks/0/body/3/lines"));
  auto* lines = view.findChild<QPlainTextEdit*>("SlotEdit");
  GPS_CHECK(lines != nullptr);
  lines->setPlainText("a();\nb();");
  view.setFocus();
  QApplication::processEvents();
  if (!Contains(script, "        a();\n        b();\n")) {  // no window focus
    QFocusEvent out(QEvent::FocusOut);
    QApplication::sendEvent(lines, &out);
  }
  GPS_CHECK(Contains(script, "        a();\n        b();\n"));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

  std::puts("-- a value from the palette goes onto a slot, not beside one");
  Drop(view, BlockPalette::kEntry, Entry(spec, "amount"),
       Middle(view, set + "/value/args/1"));
  GPS_CHECK(Contains(script, "clamp(p.r + amount, amount, 200 + 5)"));
  const std::string before = script;
  Drop(view, BlockPalette::kEntry, Entry(spec, "amount"), {700, 500});
  GPS_CHECK_EQ(script, before);
  GPS_CHECK(Contains(refused, "is a value, not a step"));

  std::puts("-- a block from the palette goes between two; one is moved");
  const auto loop = view.RectOf("/hooks/0/body/1");
  Drop(view, BlockPalette::kEntry, Entry(spec, "number = 0"),
       loop->topLeft() + QPointF(20, 1));
  GPS_CHECK(
      Contains(script, "channel\n    number = 0\n    for p in f.pixels():\n"));
  Drop(view, "application/x-gps-moved-block", "/hooks/0/body/1",
       view.RectOf("/hooks/0/body/2/body/0")->bottomLeft() + QPointF(20, 1));
  GPS_CHECK(Contains(script, "200 + 5)\n        number = 0\n"));

  std::puts("-- the keys: up, down and Delete; the hook stays");
  view.Choose(4);
  QTest::keyClick(&view, Qt::Key_Down);
  GPS_CHECK_EQ(line, 5);
  QTest::keyClick(&view, Qt::Key_Delete);
  GPS_CHECK(!Contains(script, "number = 0"));
  view.Choose(1);
  const std::string kept = script;
  QTest::keyClick(&view, Qt::Key_Delete);
  GPS_CHECK_EQ(script, kept);

  std::puts("-- the palette: its families; a double click adds at the end");
  BlockPalette palette;
  palette.Show(gps::forge::PaletteOf(
      spec, "seen = []\n\non frame(f):\n    seen.append(f.width)\n"));
  palette.resize(330, 520);
  palette.show();
  GPS_CHECK(palette.shown() > 5);
  palette.ShowFamily("Properties");
  GPS_CHECK_EQ(palette.shown(), 1);
  for (const char* family : {"Frame", "Objects", "Places", "Variables", "Lists",
                             "Functions", "Math", "Output", "Control"}) {
    palette.ShowFamily(family);
    QCoreApplication::processEvents();
    for (const QLabel* words : palette.findChildren<QLabel*>()) {
      if (!words->isVisible() || !words->wordWrap()) continue;
      GPS_CHECK(words->height() >= words->heightForWidth(words->width()));
    }
    palette.grab().save(QString(qEnvironmentVariable("GPS_SHOTS")) +
                        "/palette-" + family + ".png");
  }
  view.Choose(0);
  view.Add(Entry(spec, "number = 0"));
  GPS_CHECK(script.ends_with("    number = 0\n"));
  view.Add(Entry(spec, "amount"));
  GPS_CHECK(Contains(refused, "is a value, not a step"));

  std::puts("-- a new element: one drag makes a whole step, its loop with it");
  view.Choose(0);
  view.Show(gps::forge::BlocksOf(spec, gps::forge::StarterScript(spec)).json);
  view.grab().save(QString(qEnvironmentVariable("GPS_SHOTS")) +
                   "/blocks-new.png");
  Drop(view, BlockPalette::kEntry, Entry(spec, "p.r"),
       view.RectOf("/hooks/0")->bottomLeft() + QPointF(30, 8));
  GPS_CHECK_EQ(script, std::string("on frame(f):\n    for p in f.pixels():\n"
                                   "        p.r = 0\n"));

  std::puts("-- the left edge: put over all there is; it goes with Delete");
  Drop(view, BlockPalette::kEntry, Entry(spec, "count = 0"), {60, 200});
  Drop(view, BlockPalette::kEntry, Entry(spec, "def my_function():"),
       {60, 200});
  GPS_CHECK(script.starts_with(
      "count = 0\n\ndef my_function():\n    pass\n\non frame(f):\n"));
  QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier,
                    Middle(view, "/hooks/1/name"));
  edit = view.findChild<QLineEdit*>("SlotEdit");
  GPS_CHECK(edit != nullptr && edit->text() == "my_function");
  edit->setText("half");
  QTest::keyClick(edit, Qt::Key_Return);
  GPS_CHECK(Contains(script, "def half():\n"));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  view.Choose(3);  // the function: a double click goes on in it
  view.Add(Entry(spec, "return 0"));
  GPS_CHECK(Contains(script, "():\n    return 0\n"));
  view.Choose(1);  // what is kept holds no blocks: the hook's end
  view.Add(Entry(spec, "number = 0"));
  GPS_CHECK(script.ends_with("p.r = 0\n    number = 0\n"));
  view.resize(view.sizeHint());
  view.grab().save(QString(qEnvironmentVariable("GPS_SHOTS")) +
                   "/blocks-own.png");
  palette.ShowFamily("Functions");
  GPS_CHECK_EQ(palette.shown(), 2);
  palette.Hold(true);  // while a piece is dragged, the pieces stay
  palette.Show(gps::forge::PaletteOf(spec, script));
  QTest::qWait(20);
  GPS_CHECK_EQ(palette.shown(), 2);
  palette.Hold(false);
  QTest::qWait(20);
  GPS_CHECK_EQ(palette.shown(), 3);
  palette.grab().save(QString(qEnvironmentVariable("GPS_SHOTS")) +
                      "/palette-own.png");
  view.Choose(1);
  view.TakeChosen();
  GPS_CHECK(script.starts_with("def half():\n"));
  return gps::testing::Finish("blocksview_test");
}
