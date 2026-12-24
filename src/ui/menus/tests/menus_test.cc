// menus_test.cc – every command is in a menu once, on and off with its reason;
// the recent files; the theme.
// SPDX-License-Identifier: MIT
#include "ui/menus/menus.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QObject>
#include <QWidget>

#include "commands/commands.h"
#include "qtui/theme.h"
#include "testing/check.h"

using gps::commands::Command;
using gps::qtui::Scheme;
using gps::ui::Menus;

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  QWidget window;
  Menus menus(&window);

  std::puts("-- every command has its place, and only one");
  std::map<const QAction*, int> places;
  for (const QAction* menu : menus.bar()->actions()) {
    for (const QAction* a : menu->menu()->actions()) ++places[a];
  }
  for (const Command c : gps::commands::All()) {
    GPS_CHECK_EQ(places[menus.action(c)], 1);
  }
  GPS_CHECK(menus.Named("File") != nullptr && !menus.Named("None"));

  std::puts("-- off, with the reason; on, with what it does");
  gps::commands::State state;
  menus.Refresh(state);
  GPS_CHECK(!menus.action(Command::kRun)->isEnabled());
  GPS_CHECK_EQ(menus.action(Command::kRun)->toolTip().toStdString(),
               gps::commands::WhyOff(Command::kRun, state));
  GPS_CHECK(menus.action(Command::kNew)->isEnabled());
  std::vector<Command> wanted;
  QObject::connect(&menus, &Menus::Wanted, &menus,
                   [&](Command c) { wanted.push_back(c); });
  menus.action(Command::kNew)->trigger();
  menus.action(Command::kRun)->trigger();
  GPS_CHECK(wanted == std::vector<Command>{Command::kNew});

  std::puts("-- the recent files, and the theme that is on");
  std::string opened;
  QObject::connect(&menus, &Menus::OpenWanted, &menus,
                   [&](const std::string& path) { opened = path; });
  menus.ShowRecent({"/a/R&D.conf"});
  auto* recent = menus.Named("File")->findChild<QMenu*>();
  for (QMenu* m : window.findChildren<QMenu*>()) {
    if (m->title() == "Open &Recent") recent = m;
  }
  recent->actions().front()->trigger();
  GPS_CHECK_EQ(opened, "/a/R&D.conf");
  menus.ShowScheme(Scheme::kLight);
  GPS_CHECK(menus.ShownScheme() == Scheme::kLight);
  return gps::testing::Finish("menus_test");
}
