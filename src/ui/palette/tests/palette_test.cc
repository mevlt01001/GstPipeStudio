// palette_test.cc – typed text picks and orders the entries; Enter runs the
// chosen one, an entry that cannot run is shown but not run, Escape goes.
// SPDX-License-Identifier: MIT
#include "ui/palette/palette.h"

#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QLineEdit>
#include <QListWidget>
#include <QTest>
#include <QWidget>
#include <Qt>

#include "qtui/theme.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  using gps::ui::Match;
  using gps::ui::PaletteEntry;
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);

  std::puts("-- matching");
  GPS_CHECK(Match("save", "Save") > Match("save", "Save As"));
  GPS_CHECK(Match("save", "Save As") > Match("as", "Save As"));
  GPS_CHECK(Match("as", "Save As") > Match("av", "Save As"));
  GPS_CHECK(Match("vts", "videotestsrc") > 0);  // its letters in order
  GPS_CHECK_EQ(Match("xyz", "videotestsrc"), 0);
  GPS_CHECK(Match("", "anything") > 0);
  GPS_CHECK(Match("SAVE", "save as") > 0);

  QWidget window;
  window.resize(900, 600);
  window.show();
  gps::ui::CommandPalette palette(&window);
  std::vector<std::string> ran;
  const auto entry = [&ran](const char* text, const char* why = "") {
    return PaletteEntry{text, "Command", "", why,
                        [&ran, text] { ran.emplace_back(text); }};
  };
  palette.Open({entry("Save"), entry("Save As"), entry("Run", "Validate first"),
                entry("videotestsrc")});
  GPS_CHECK(palette.isVisible());
  GPS_CHECK_EQ(palette.shown(), 4);
  GPS_CHECK(palette.SearchField().hasFocus() || !window.isActiveWindow());

  std::puts("-- typed: picked and ordered; Enter runs the first");
  QTest::keyClicks(&palette.SearchField(), "as");
  GPS_CHECK_EQ(palette.shown(), 1);  // Save As; "save" has no s after its a
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(ran == std::vector<std::string>{"Save As"});
  GPS_CHECK(!palette.isVisible());

  std::puts("-- what it is counts too, behind the names");
  palette.Open({{"autovideosink", "Auto video sink", "", "", {}},
                {"videobox", "Adds a frame", "", "", {}}},
               "What comes next?");
  GPS_CHECK(palette.SearchField().placeholderText() == "What comes next?");
  QTest::keyClicks(&palette.SearchField(), "adds");
  GPS_CHECK_EQ(palette.shown(), 1);
  QTest::keyClicks(&palette.SearchField(), "zzz");
  GPS_CHECK_EQ(palette.shown(), 0);  // it says so
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(palette.isVisible());
  QTest::keyClick(&palette.SearchField(), Qt::Key_Escape);

  std::puts("-- one that cannot run is shown, not run");
  palette.Open({entry("Run", "Validate first")});
  GPS_CHECK_EQ(palette.shown(), 1);
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK_EQ(ran.size(), 1U);
  GPS_CHECK(palette.isVisible());
  QTest::keyClick(&palette.SearchField(), Qt::Key_Escape);
  GPS_CHECK(!palette.isVisible());

  std::puts("-- Down picks the next");
  palette.Open({entry("Save"), entry("Save As")});
  QTest::keyClick(&palette.SearchField(), Qt::Key_Down);
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(ran.back() == "Save As");
  return gps::testing::Finish("palette_test");
}
