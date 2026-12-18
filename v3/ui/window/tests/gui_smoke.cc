// gui_smoke.cc – the window with the real engine: an example is opened,
// validated, run until its first log line and sample, and stopped (the examples
// are live and never end). Saves what it drew to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QString>
#include <QTabWidget>
#include <QTest>

#include "commands/commands.h"
#include "doc/environment/environment.h"
#include "engine/api/api.h"
#include "engine/supervisor/supervisor.h"
#include "gst/base/init.h"
#include "qtui/prompt.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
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
  std::optional<std::string> AskName(const std::string&,
                                     const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskLines(const std::string&,
                                      const std::string&) override {
    return std::nullopt;
  }
  std::optional<std::string> AskOpenPath() override { return std::nullopt; }
  std::optional<std::string> AskSavePath() override { return std::nullopt; }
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
  gps::engine::SupervisorEngine engine({std::getenv("GPS_WORKER"), {}});
  NoQuestions prompt;
  Window w(
      engine, {}, [&] { return gps::doc::Check("", engine.Version()); },
      &prompt);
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
  Shoot(w, "smoke-open");

  std::puts("-- run until it logs, then stop");
  w.action(Command::kRun)->trigger();
  GPS_CHECK(QTest::qWaitFor([&] { return !w.log().text().empty(); }, 30000));
  GPS_CHECK(QTest::qWaitFor([&] { return w.metrics().rows() > 0; }, 30000));
  w.findChild<QTabWidget*>()->setCurrentWidget(&w.metrics());
  Shoot(w, "smoke-metrics");
  w.action(Command::kStop)->trigger();
  GPS_CHECK(settled());
  std::printf("%s\n", w.log().text().c_str());
  GPS_CHECK(Contains(w.log().text(), "— Stopped after"));
  Shoot(w, "smoke-run");
  return gps::testing::Finish("gui_smoke");
}
