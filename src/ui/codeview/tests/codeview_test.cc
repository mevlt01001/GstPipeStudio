// codeview_test.cc – the editor: typing, the indent, undo, what is offered.
// SPDX-License-Identifier: MIT
#include "ui/codeview/codeview.h"

#include <cstdio>
#include <string>
#include <vector>

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QTest>
#include <QTextCursor>
#include <Qt>

#include "qtui/theme.h"
#include "testing/check.h"

using gps::ui::CodeView;

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);
  CodeView view(CodeView::Language::kScript);
  view.resize(500, 300);
  view.show();
  int edits = 0;
  std::vector<int> lines;
  QObject::connect(&view, &CodeView::Edited, [&] { ++edits; });
  QObject::connect(&view, &CodeView::LineChosen,
                   [&](int line) { lines.push_back(line); });

  std::puts("-- shown text is not an edit, and cannot be undone away");
  view.ShowCode("on frame(f):");
  GPS_CHECK_EQ(edits, 0);
  GPS_CHECK(!view.document()->isUndoAvailable());

  std::puts("-- Enter keeps the indent, one deeper after a colon");
  view.moveCursor(QTextCursor::End);
  QTest::keyClick(&view, Qt::Key_Return);
  QTest::keyClicks(&view, "n = 1");
  QTest::keyClick(&view, Qt::Key_Return);
  GPS_CHECK_EQ(view.Code(), std::string("on frame(f):\n    n = 1\n    "));
  QTest::keyClick(&view, Qt::Key_Backspace);
  GPS_CHECK_EQ(view.Code(), std::string("on frame(f):\n    n = 1\n"));
  QTest::keyClick(&view, Qt::Key_Tab);
  GPS_CHECK_EQ(view.Code(), std::string("on frame(f):\n    n = 1\n    "));
  GPS_CHECK(edits > 0);
  GPS_CHECK_EQ(lines.back(), 3);

  std::puts("-- a text put in from outside is one step to undo");
  const std::string typed = view.Code();
  view.Replace("on frame(f):\n    pass\n");
  GPS_CHECK_EQ(view.Code(), std::string("on frame(f):\n    pass\n"));
  view.undo();
  GPS_CHECK_EQ(view.Code(), typed);

  std::puts("-- the words that fit are offered, one is taken with Enter");
  view.SetWords({{"amount", "a property"}, {"clamp(v, 0, 255)", ""}});
  view.ShowCode("on frame(f):\n    n = ");
  view.moveCursor(QTextCursor::End);
  QTest::keyClicks(&view, "am");
  auto* completer = view.findChild<QCompleter*>();
  GPS_CHECK(completer->popup()->isVisible());
  QTest::keyClick(completer->popup(), Qt::Key_Return);
  GPS_CHECK_EQ(view.Code(), std::string("on frame(f):\n    n = amount"));

  std::puts("-- Enter after a number or a whole word ends the line");
  view.SetWords({{"0 + 1", ""}, {"p", ""}, {"p.r", ""}, {"p.r = 0", ""}});
  for (const char* line : {"n = 0", "n = p", "n = p.r"}) {
    view.ShowCode("");
    QTest::keyClicks(&view, line);
    GPS_CHECK(!completer->popup()->isVisible());
    QTest::keyClick(&view, Qt::Key_Return);
    GPS_CHECK_EQ(view.Code(), std::string(line) + "\n");
  }
  QTest::keyClicks(&view, "p.");
  GPS_CHECK(completer->popup()->isVisible());
  completer->popup()->hide();
  view.ShowCode("on frame(f):\n    n = amount");

  std::puts("-- a problem is under its word; lines past the end are ignored");
  view.SetMarks({{2, 9, true, "there is no name"}, {40, 1, true, "x"}});
  GPS_CHECK_EQ(view.extraSelections().size(), 1);
  GPS_CHECK_EQ(view.extraSelections()[0].cursor.selectedText().toStdString(),
               std::string("amount"));
  view.Light(1, 2);
  GPS_CHECK_EQ(view.extraSelections().size(), 3);

  std::puts("-- a word replaced, lines put after the cursor's");
  view.ShowCode("on frame(f):\n    n = amoun + 1\n");
  view.ReplaceWord(2, 9, "amount");
  view.GoTo(1);
  view.InsertAfterLine("if n > 0:\n    pass");
  GPS_CHECK_EQ(view.Code(),
               std::string("on frame(f):\n    if n > 0:\n        pass\n"
                           "    n = amount + 1\n"));

  std::puts("-- another theme colours the text anew: not an edit");
  const int before = edits;
  gps::qtui::Apply(gps::qtui::Scheme::kLight);
  QApplication::processEvents();
  GPS_CHECK_EQ(edits, before);

  std::puts("-- one that grows is as tall as its text");
  CodeView grown(CodeView::Language::kCpp);
  grown.SetGrows();
  grown.ShowCode("a\n");
  const int two = grown.sizeHint().height();
  grown.ShowCode("a\nb\nc\nd\n");
  GPS_CHECK(grown.sizeHint().height() > two);
  return gps::testing::Finish("codeview_test");
}
