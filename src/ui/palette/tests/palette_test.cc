// palette_test.cc – typed words pick and order the entries; Enter runs the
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

#include "model/kind/kind.h"
#include "model/stock/stock.h"
#include "qtui/theme.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  using gps::ui::PaletteEntry;
  const QApplication app(argc, argv);
  gps::qtui::Apply(gps::qtui::Scheme::kDark);

  QWidget window;
  window.resize(900, 600);
  window.show();
  gps::ui::CommandPalette palette(&window);
  std::vector<std::string> ran;
  const auto entry = [&ran](const char* text, const char* words = "",
                            const char* why = "") {
    return PaletteEntry{
        .text = text, .words = words, .why_off = why, .run = [&ran, text] {
          ran.emplace_back(text);
        }};
  };
  palette.Open({entry("Save As"), entry("Save"),
                entry("Run", "Plays it", "Not checked yet"),
                entry("videotestsrc", "A test picture")});
  GPS_CHECK(palette.isVisible());
  GPS_CHECK_EQ(palette.shown(), 4);
  GPS_CHECK(palette.SearchField().hasFocus() || !window.isActiveWindow());

  std::puts("-- typed: picked, the best first; Enter runs it");
  QTest::keyClicks(&palette.SearchField(), "save");
  GPS_CHECK_EQ(palette.shown(), 2);
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(ran == std::vector<std::string>{"Save"});  // all of its name
  GPS_CHECK(!palette.isVisible());

  std::puts("-- what it does counts too, and what one types for an element");
  const gps::model::StockItem camera{.name = "v4l2src",
                                     .kind = gps::model::Kind::kSource,
                                     .words = "A camera on this computer",
                                     .more = "Video Source",
                                     .typed = "webcam usb",
                                     .everyday = true};
  palette.Open({entry("autovideosink", "A window"),
                gps::ui::EntryOf(camera, [&ran] { ran.emplace_back("cam"); })},
               "What comes next?");
  GPS_CHECK(palette.SearchField().placeholderText() == "What comes next?");
  QTest::keyClicks(&palette.SearchField(), "webcam");
  GPS_CHECK_EQ(palette.shown(), 1);
  QTest::keyClicks(&palette.SearchField(), "zzz");
  GPS_CHECK_EQ(palette.shown(), 0);  // it says so
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(palette.isVisible());
  QTest::keyClick(&palette.SearchField(), Qt::Key_Escape);
  GPS_CHECK(!palette.isVisible());

  std::puts("-- one that cannot run is shown, passed over, not run");
  palette.Open({entry("Run", "Plays it", "Not checked yet"), entry("Save"),
                entry("Quit")});
  GPS_CHECK_EQ(palette.shown(), 3);
  QTest::keyClick(&palette.SearchField(), Qt::Key_Down);
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK(ran.back() == "Quit");
  palette.Open({entry("Run", "Plays it", "Not checked yet")});
  QTest::keyClick(&palette.SearchField(), Qt::Key_Return);
  GPS_CHECK_EQ(ran.size(), 2U);
  GPS_CHECK(palette.isVisible());
  return gps::testing::Finish("palette_test");
}
