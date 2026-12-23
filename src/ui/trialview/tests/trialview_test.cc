// trialview_test.cc – ui.trialview: two pictures in step and what is said, one
// for a source, none with why not. Saves it to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include "ui/trialview/trialview.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <QApplication>
#include <QDir>
#include <QString>
#include <QTest>
#include <QToolButton>

#include "forge/trial/trial.h"
#include "qtui/theme.h"
#include "testing/check.h"

using gps::testing::Contains;

namespace {

std::string Frame(const char* pixel) {
  std::string all;
  constexpr std::size_t kPixels =
      static_cast<std::size_t>(gps::forge::kTrialWidth) *
      gps::forge::kTrialHeight;
  for (std::size_t i = 0; i < kPixels; ++i) all.append(pixel, 4);
  return all;
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  gps::ui::TrialView view;
  view.resize(900, 240);
  view.show();
  auto* use = view.findChild<QToolButton*>("Primary");
  int wanted = 0;
  QObject::connect(&view, &gps::ui::TrialView::UseWanted, [&] { ++wanted; });

  std::puts("-- before and after, moving");
  gps::forge::Trial t;
  t.before = {Frame("\xc0\x20\x20\xff"), Frame("\xc0\x20\x40\xff")};
  t.after = {Frame("\x3f\x20\x20\xff"), Frame("\x3f\x20\x40\xff")};
  t.changed_percent = 100;
  t.mean_before = {192, 32, 32};
  t.mean_after = {63, 32, 32};
  view.Show(t);
  GPS_CHECK(view.Moving() && Contains(view.text(), "red went from 192 to 63"));
  GPS_CHECK(use && use->isVisible());
  QTest::qWait(50);
  if (const char* dir = std::getenv("GPS_SHOTS")) {
    QDir().mkpath(dir);
    view.grab().save(QString(dir) + "/trial.png");
  }
  if (use) use->click();
  GPS_CHECK_EQ(wanted, 1);

  std::puts("-- nothing to show");
  view.ShowText("It did not play");
  GPS_CHECK(!view.Moving() && view.text() == "It did not play");
  GPS_CHECK(use && !use->isVisible());
  return gps::testing::Finish("trialview_test");
}
