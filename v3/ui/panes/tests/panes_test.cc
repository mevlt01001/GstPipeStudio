// panes_test.cc – the validation pane's head and rows, a row click, and the
// log pane's lines and end. Saves what it drew to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QString>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/panes/logpane.h"
#include "ui/panes/validationpane.h"

namespace engine = gps::engine;
using gps::testing::Contains;
using gps::ui::LogPane;
using gps::ui::ValidationPane;

namespace {

void Shoot(QWidget& widget, const char* name) {
  const char* dir = std::getenv("GPS_SHOTS");
  if (!dir) return;
  QDir().mkpath(dir);
  QApplication::processEvents();
  widget.grab().save(QString(dir) + "/" + name + ".png");
}

std::string Head(const ValidationPane& pane) {
  return pane.findChild<QLabel*>()->text().toStdString();
}

}  // namespace

int main(int argc, char** argv) {
  const QApplication app(argc, argv);
  gps::qtui::Apply();
  QWidget window;
  auto* layout = new QVBoxLayout(&window);
  auto* validation = new ValidationPane;
  auto* log = new LogPane;
  layout->addWidget(validation);
  layout->addWidget(log);
  window.resize(800, 420);
  window.show();

  std::puts("-- nothing yet");
  GPS_CHECK_EQ(Head(*validation), "Not validated yet");
  GPS_CHECK_EQ(validation->rows(), 0);

  std::puts("-- ok and complete: no rows");
  gps::doc::Validation v;
  v.report.complete = true;
  v.report.ms = 42;
  validation->Show(v);
  GPS_CHECK_EQ(Head(*validation), "OK · complete · 42 ms");
  GPS_CHECK_EQ(validation->rows(), 0);

  std::puts("-- every kind of problem is a row");
  v.report.complete = false;
  v.report.ms = 0;
  v.report.diagnostics = {{"dec", "", "no decoder for this stream", true},
                          {"q", "", "dropping buffers", false}};
  v.report.refused = {
      {{"conv", "src", -1}, {"mix", "sink_%u"}, "not-negotiated"}};
  v.report.missing = {{"demux", "video_%u", 0}};
  engine::PadReport free;
  free.element = "tee";
  free.pad = "src_1";
  free.is_src = true;
  engine::PadReport done = free;
  done.pad = "src_0";
  done.linked = true;
  v.report.pads = {free, done};
  v.left = {"far"};
  validation->Show(v);
  GPS_CHECK_EQ(Head(*validation), "OK · not complete");
  GPS_CHECK_EQ(validation->rows(), 6);
  auto* tree = validation->findChild<QTreeWidget*>();
  GPS_CHECK(Contains(tree->topLevelItem(2)->text(2).toStdString(),
                     "link to mix.sink_%u refused: not-negotiated"));
  GPS_CHECK(tree->topLevelItem(3)->text(1) == "video_%u#0");
  GPS_CHECK(tree->topLevelItem(4)->text(2) == "free src pad: link it");
  Shoot(window, "panes");

  std::puts("-- a row click names its element");
  std::vector<std::string> clicked;
  QObject::connect(validation, &ValidationPane::ElementClicked,
                   [&](const std::string& e) { clicked.push_back(e); });
  emit tree->itemClicked(tree->topLevelItem(5), 0);
  GPS_CHECK(clicked == std::vector<std::string>{"far"});

  std::puts("-- an error: its element and message");
  gps::doc::Validation failed;
  failed.report.status = engine::Report::Status::kError;
  failed.report.message = "could not link";
  failed.report.error_element = "conv";
  validation->Show(failed);
  GPS_CHECK_EQ(Head(*validation), "Error — could not link");
  GPS_CHECK(validation->rows() == 1 &&
            tree->topLevelItem(0)->text(0) == "conv");

  std::puts("-- the log: lines, then how the run ended");
  log->Append("Setting pipeline to PLAYING");
  engine::RunResult stopped;
  stopped.end = engine::RunResult::End::kInterrupted;
  stopped.ms = 2500;
  log->Finished(stopped);
  GPS_CHECK_EQ(log->text(),
               "Setting pipeline to PLAYING\n— Stopped after 2.5 s");
  engine::RunResult error;
  error.element = "sink";
  error.message = "no display";
  log->Finished(error);
  GPS_CHECK(Contains(log->text(), "— Failed after 0.0 s · sink: no display"));
  Shoot(window, "panes-log");
  log->Clear();
  GPS_CHECK(log->text().empty());
  return gps::testing::Finish("panes_test");
}
