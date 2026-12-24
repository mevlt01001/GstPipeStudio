// help_test.cc – every window of the Help menu: what it says, what its buttons
// do, and that nothing opens a page by itself. Saves what it drew to
// $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include "ui/help/help.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QString>
#include <QTest>
#include <QWidget>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "doc/support/support.h"
#include "os/packages/packages.h"
#include "qtui/theme.h"
#include "testing/check.h"

namespace doc = gps::doc;
using gps::commands::Command;
using gps::testing::Contains;
using gps::ui::Help;

namespace {

QDialog* Open() {
  return qobject_cast<QDialog*>(QApplication::activeModalWidget());
}

void Shoot(const char* name) {
  QApplication::processEvents();
  const char* dir = std::getenv("GPS_SHOTS");
  if (!dir || !Open()) return;
  QDir().mkpath(dir);
  Open()->grab().save(QString(dir) + "/help-" + name + ".png");
}

// Everything it says.
std::string Said() {
  std::string all;
  for (const QLabel* l : Open()->findChildren<QLabel*>()) {
    all += l->text().toStdString() + "\n";
  }
  return all;
}

QPushButton* Button(const char* text) {
  for (QPushButton* b : Open()->findChildren<QPushButton*>()) {
    if (b->text().remove('&') == text) return b;
  }
  return nullptr;
}

void Close() {
  QTest::keyClick(Open(), Qt::Key_Escape);
  QApplication::processEvents();
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  QWidget window;
  window.resize(900, 600);
  window.show();
  QMenuBar menus;
  QMenu* pipeline = menus.addMenu("&Pipeline");
  pipeline->addAction("&Run")->setShortcut(QKeySequence("Ctrl+Return"));
  pipeline->addAction("Without keys");
  menus.addMenu("&Empty")->addAction("Nothing here has keys");

  std::vector<std::string> pages, examples;
  std::vector<doc::Lack> lacking;
  Help help({std::string(GPS_REPO_ROOT) + "/examples",
             std::string(GPS_REPO_ROOT) + "/packaging/licenses",
             [] {
               doc::SupportInfo info;
               info.app = "1.0.0";
               info.gstreamer = "1.20.3";
               info.system = "Ubuntu 22.04.5 LTS";
               info.arch = "x86_64";
               info.home = "/home/someone";
               return info;
             },
             [&pages](const std::string& url) { pages.push_back(url); }},
            {[](doc::SupportInfo& info) {
               info.validation = "no picture came from /home/someone/a.mp4";
               info.log = {"first line", "last line"};
             },
             [&lacking] { return lacking; },
             [] { return std::string("GStreamer 1.20.3 is ready"); }},
            menus, &window);
  QObject::connect(
      &help, &Help::ExampleWanted, &help,
      [&examples](const std::string& path) { examples.push_back(path); });

  std::puts("-- the guide: the one entry that opens a page at once");
  help.Do(Command::kGuide);
  GPS_CHECK(pages.size() == 1 && Contains(pages[0], "/GstPipeStudio/guide/"));
  GPS_CHECK(Open() == nullptr);

  std::puts("-- an example: its words, what can be set, and it opens");
  help.Do(Command::kExample);
  auto* list = Open()->findChild<QListWidget*>();
  const auto found =
      list->findItems("Watch a network camera", Qt::MatchExactly);
  GPS_CHECK_EQ(found.size(), 1);
  list->setCurrentItem(found.at(0));
  GPS_CHECK(Contains(Said(), "RTSP camera"));
  GPS_CHECK(Contains(Said(), "What you can set:\naddress – the camera's"));
  Shoot("example");
  Button("Open")->click();
  QApplication::processEvents();
  GPS_CHECK(examples.size() == 1 &&
            examples[0].ends_with("/examples/network-camera.conf"));
  GPS_CHECK(Open() == nullptr);

  std::puts("-- the keys: the menus' own, by menu");
  help.Do(Command::kShortcuts);
  GPS_CHECK(Contains(Said(), "PIPELINE") && Contains(Said(), "Run\n"));
  GPS_CHECK(!Contains(Said(), "Without keys") && !Contains(Said(), "EMPTY"));
  GPS_CHECK(Contains(Said(), "ON THE CANVAS"));
  Shoot("shortcuts");
  Close();

  std::puts("-- what is missing: nothing, then two things and one command");
  help.Do(Command::kMissing);
  GPS_CHECK(Contains(Said(), "GStreamer 1.20.3 is ready"));
  GPS_CHECK(Contains(Said(), "Nothing that most people need is missing."));
  GPS_CHECK(Button("Copy the Command") == nullptr);
  Close();
  for (const char* element : {"x264enc", "avdec_h264"}) {
    lacking.push_back({"for a test", gps::os::NotInstalled({element}, {})[0]});
  }
  help.Do(Command::kMissing);
  GPS_CHECK(Contains(Said(), "x264enc") && Contains(Said(), "avdec_h264"));
  Shoot("missing");
  Button("Copy the Command")->click();
  GPS_CHECK_EQ(QApplication::clipboard()->text().toStdString(),
               doc::InstallCommand(lacking));
  GPS_CHECK(Contains(doc::InstallCommand(lacking), "gstreamer1.0-libav"));
  Close();

  std::puts("-- a report: seen as it is written, sent by nobody but the user");
  help.Do(Command::kReport);
  QPlainTextEdit* report = nullptr;
  for (auto* t : Open()->findChildren<QPlainTextEdit*>()) {
    if (t->isReadOnly()) report = t;
  }
  QTest::keyClicks(Open()->findChild<QLineEdit*>(), "No picture");
  for (auto* t : Open()->findChildren<QPlainTextEdit*>()) {
    if (!t->isReadOnly()) t->setPlainText("I pressed Run");
  }
  const std::string body = report->toPlainText().toStdString();
  GPS_CHECK(Contains(body, "I pressed Run") && Contains(body, "last line"));
  GPS_CHECK(Contains(body, "no picture came from ~/a.mp4"));
  GPS_CHECK(!Contains(body, "someone"));
  GPS_CHECK(Contains(Said(), "Nothing is sent from here."));
  Shoot("report");
  Button("Copy the Report")->click();
  GPS_CHECK_EQ(QApplication::clipboard()->text().toStdString(), body);
  GPS_CHECK_EQ(pages.size(), 1u);
  Button("Open on GitHub")->click();
  GPS_CHECK(pages.size() == 2 && Contains(pages[1], "/issues/new?title=No"));
  Close();

  std::puts("-- the licences, each whole");
  help.Do(Command::kLicenses);
  list = Open()->findChild<QListWidget*>();
  list->setCurrentItem(list->findItems("LGPL 3", Qt::MatchExactly).at(0));
  GPS_CHECK(Contains(
      Open()->findChild<QPlainTextEdit*>()->toPlainText().toStdString(),
      "GNU LESSER GENERAL PUBLIC LICENSE"));
  Shoot("licenses");
  Close();

  std::puts("-- about: the three versions, and the project's page");
  help.Do(Command::kAbout);
  GPS_CHECK(Contains(Said(), "GstPipeStudio 1.0.0"));
  GPS_CHECK(
      Contains(Said(), std::string("GStreamer 1.20.3, Qt ") + qVersion()));
  Shoot("about");
  Button("Project Page")->click();
  GPS_CHECK(pages.size() == 3 && Contains(pages[2], "github.com"));
  Close();
  GPS_CHECK(Open() == nullptr);
  return gps::testing::Finish("help_test");
}
