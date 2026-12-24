// historypane_test.cc – ui.history: versions listed, one chosen; how a time is
// said.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>

#include <QApplication>
#include <QDateTime>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QString>
#include <Qt>

#include "doc/versions/versions.h"
#include "os/files/files.h"
#include "qtui/words.h"
#include "testing/check.h"
#include "ui/history/history.h"

int main(int argc, char** argv) {
  const QApplication app(argc, argv);

  std::puts("-- a time, as people say it");
  const auto at = [](const char* text) {
    return QDateTime::fromString(text, Qt::ISODate);
  };
  const QDateTime now = at("2026-12-22T10:00:00");
  using gps::qtui::WhenText;
  GPS_CHECK(WhenText(at("2026-12-22T09:04:59"), now) == "Today 09:04");
  GPS_CHECK(WhenText(at("2026-12-21T23:59:00"), now) == "Yesterday 23:59");
  GPS_CHECK(WhenText(at("2026-12-09T15:04:00"), now) == "9 Dec 2026 15:04");

  std::puts("-- the versions of a file, the newest first; one is chosen");
  const gps::os::TempFolder tmp("gps-history");
  const std::string file = tmp.path() + "/a.conf";
  const std::string head = "[gstpipestudio]\nversion=1\n";
  const std::string queue = head + "\n[element:q]\nfactory=queue\n";
  for (const std::string& text : {head, queue, head}) {
    GPS_CHECK(!gps::doc::KeepVersion(file, text));
    GPS_CHECK(!gps::os::WriteFileAtomic(file, text));
  }
  gps::ui::HistoryPane pane;
  pane.show();
  GPS_CHECK(!pane.list().isVisible());
  pane.Show(file);
  GPS_CHECK(pane.list().isVisible() && pane.list().count() == 2);
  GPS_CHECK(pane.list().item(0)->toolTip().contains("removed q"));
  GPS_CHECK(pane.list().item(0)->text().startsWith("Today") ||
            pane.list().item(0)->text().startsWith("Yesterday"));
  std::string wanted;
  QObject::connect(
      &pane, &gps::ui::HistoryPane::Wanted,
      [&](const std::string& path, const QString&) { wanted = path; });
  auto* back = pane.findChild<QPushButton*>();
  GPS_CHECK(back && !back->isEnabled());
  pane.list().setCurrentRow(1);
  if (back) back->click();
  GPS_CHECK(wanted == gps::doc::Versions(file)[1].path);
  pane.Show("");
  GPS_CHECK(pane.list().count() == 0 && !pane.list().isVisible());
  return gps::testing::Finish("historypane_test");
}
