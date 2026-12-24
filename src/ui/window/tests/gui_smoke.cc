// gui_smoke.cc – the window with the real engine: an example is opened,
// validated, run until its first log line and sample, and stopped (the examples
// are live and never end). Saves what it drew to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QString>
#include <QTabWidget>
#include <QTest>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "engine/api/api.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "qtui/prompt.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/blocksview/blocksview.h"
#include "ui/codeview/codeview.h"
#include "ui/elementstudio/elementstudio.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/trialview/trialview.h"
#include "ui/window/window.h"

using gps::commands::Command;
using gps::testing::Contains;
using gps::ui::Window;

namespace {

// Nothing is asked: the example is not changed.
struct NoQuestions : gps::qtui::Prompt {
  gps::qtui::SaveAnswer AskSave(const std::string&) override {
    GPS_CHECK(false);
    return gps::qtui::SaveAnswer::kCancel;
  }
  void ShowError(const std::string& text) override {
    std::printf("   error: %s\n", text.c_str());
    GPS_CHECK(false);
  }
  std::optional<std::string> AskName(const std::string&, const std::string&,
                                     const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskLines(const std::string&,
                                      const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskOpenPath() override { return std::nullopt; }
  std::optional<std::string> AskSavePath() override { return std::nullopt; }
  std::optional<std::string> AskFolder(const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskProject(const std::string&) override {
    return std::nullopt;
  }
  // The name proposed, into folder.
  std::optional<gps::qtui::PackageAnswer> AskPackage(
      const gps::qtui::PackageAnswer& p) override {
    return gps::qtui::PackageAnswer{p.name, "", "", folder};
  }
  std::optional<gps::qtui::ElementAnswer> AskElement(
      const std::vector<std::string>&) override {
    return gps::qtui::ElementAnswer{"smoke_filter", "Smoke filter", 0};
  }
  std::optional<std::string> AskChoice(
      const std::string&, const std::string&,
      const std::vector<std::string>&) override {
    return std::nullopt;
  }
  void ShowFile(const std::string&) override {}
  std::string folder;
};

void Shoot(Window& w, const char* name) {
  const char* dir = std::getenv("GPS_SHOTS");
  if (!dir) return;
  QDir().mkpath(dir);
  QApplication::processEvents();
  w.grab().save(QString(dir) + "/" + name + ".png");
}

}  // namespace

int main(int argc, char** argv) {
  std::string why;
  GPS_CHECK(gps::gst::Init(&argc, &argv, &why));
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  const gps::os::TempFolder out("gps-gui-smoke");
  const std::string plugins = out.path() + "/plugins";
  gps::engine::SupervisorEngine engine(
      {std::getenv("GPS_WORKER"), {gps::forge::Binaries(plugins)}});
  NoQuestions prompt;
  prompt.folder = out.path();
  Window w(
      engine,
      {{}, {std::getenv("GPS_KIT"), ""}, {plugins, std::getenv("GPS_SDK")}, ""},
      [&] { return gps::doc::Check("", engine.Version()); }, &prompt);
  w.show();
  w.Start();
  w.Open(std::getenv("GPS_EXAMPLE"));
  const auto settled = [&] {
    return QTest::qWaitFor([&] { return w.idle(); }, 30000);
  };

  std::puts("-- opened and validated: ready to run");
  GPS_CHECK(settled());
  const auto& v = w.session().validation();
  GPS_CHECK(v && v->report.status == gps::engine::Report::Status::kOk &&
            v->report.complete);
  GPS_CHECK(w.action(Command::kRun)->isEnabled());
  std::size_t sizes = 0;  // written beside each link
  for (const QGraphicsItem* i : w.document().canvas().scene()->items()) {
    const auto* t = qgraphicsitem_cast<const QGraphicsSimpleTextItem*>(i);
    if (t != nullptr && t->text() == "320×240") ++sizes;
  }
  GPS_CHECK_EQ(sizes, w.session().graph().links().size());
  Shoot(w, "smoke-open");

  std::puts("-- run until it logs, then stop");
  w.action(Command::kRun)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return !w.log().text().empty(); }, 30000));
  GPS_CHECK(QTest::qWaitFor([&] { return w.metrics().rows() > 0; }, 30000));
  w.document().findChild<QTabWidget*>()->setCurrentWidget(&w.metrics());
  Shoot(w, "smoke-metrics");
  w.action(Command::kStop)->trigger();
  GPS_CHECK(settled());
  std::printf("%s\n", w.log().text().c_str());
  GPS_CHECK(Contains(w.log().text(), "— Stopped after"));
  Shoot(w, "smoke-run");

  std::puts("-- export: the example as a shared library");
  GPS_CHECK(w.action(Command::kExport)->isEnabled());
  w.action(Command::kExport)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return w.idle(); }, 180000));
  const std::string library = out.path() + "/libpipeline_01_live_baseline.so";
  std::printf("%s\n", w.log().text().c_str());
  GPS_CHECK(gps::os::Exists(library) &&
            gps::os::Exists(out.path() + "/INTEGRATION.md"));
  GPS_CHECK(Contains(w.log().text(), "Made " + library));
  Shoot(w, "smoke-export");

  std::puts("-- a custom element: made of blocks, installed, in the catalog");
  w.action(Command::kNewElement)->trigger();
  GPS_CHECK(w.studio() != nullptr);
  gps::ui::ElementStudio& studio = *w.studio();
  studio.script().Replace(
      "on frame(f):\n    for p in f.pixels():\n        p.r = 255 - p.r\n");
  GPS_CHECK(QTest::qWaitFor([&] { return w.idle(); }, 300000));
  GPS_CHECK(studio.blocks().RectOf("/hooks/0/body/0/body/0").has_value());
  GPS_CHECK_EQ(studio.errors(), 0);  // the compiler's word too
  w.action(Command::kBuildElement)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return w.idle(); }, 300000));
  std::printf("%s\n", studio.output().text().c_str());
  GPS_CHECK(Contains(studio.output().text(), "Installed "));
  GPS_CHECK(std::holds_alternative<gps::model::FactoryInfo>(
      engine.Factory("smoke_filter")));
  GPS_CHECK(studio.Result().Moving());
  std::printf("%s\n", studio.Result().text().c_str());
  GPS_CHECK(Contains(studio.Result().text(), "of the picture changed"));
  Shoot(w, "smoke-element");

  std::puts("-- used in a pipeline of its own, ready to run");
  emit studio.UseWanted();
  GPS_CHECK(settled());
  GPS_CHECK_EQ(w.session().graph().elements().size(), size_t{5});
  Shoot(w, "smoke-use");

  std::puts("-- it is played: every pixel's red is turned over");
  const auto frame = [&](const std::string& middle) {
    const std::string conf = out.path() + "/play.conf", raw = conf + ".raw";
    GPS_CHECK(!gps::os::WriteFileAtomic(
        conf,
        "[gstpipestudio]\nversion=1\nname=play\ncomplete=1\nnext=3\n\n"
        "[element:a]\nfactory=videotestsrc\nprop.num-buffers=1\n\n"
        "[element:b]\nfactory=" +
            middle +
            "\n\n"
            "[element:c]\nfactory=filesink\nprop.location=" +
            raw +
            "\n\n"
            "[link:0]\nsrc=a\nsrcpad=src\nsink=b\nsinkpad=sink\n\n"
            "[link:1]\nsrc=b\nsrcpad=src\nsink=c\nsinkpad=sink\n"));
    w.Open(conf);
    GPS_CHECK(settled());
    GPS_CHECK(w.action(Command::kRun)->isEnabled());
    w.action(Command::kRun)->trigger();
    GPS_CHECK(settled());
    std::printf("%s\n", w.log().text().c_str());
    w.action(Command::kCloseTab)->trigger();
    return gps::os::ReadFile(raw).value_or("");
  };
  const std::string now = frame("smoke_filter");
  // As a new filter comes, with nothing said of formats: RGBA, 320 x 240.
  GPS_CHECK_EQ(now.size(), size_t{320 * 240 * 4});
  if (now.size() >= 4) {  // videotestsrc's first bar is grey or white
    const auto at = [&](size_t i) {
      return static_cast<unsigned char>(now[i]);
    };
    std::printf("first pixel: %d %d %d\n", at(0), at(1), at(2));
    GPS_CHECK_EQ(at(0) + at(1), 255);
    GPS_CHECK(at(0) != at(1) && at(1) == at(2));
  }
  return gps::testing::Finish("gui_smoke");
}
