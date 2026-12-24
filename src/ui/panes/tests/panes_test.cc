// panes_test.cc – the validation pane's head and rows, a row click, the log
// pane's lines and end, the metrics pane's table and chart. Saves what it drew
// to $GPS_SHOTS.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QLabel>
#include <QMouseEvent>
#include <QPointF>
#include <QPushButton>
#include <QString>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include "doc/session/session.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "os/packages/packages.h"
#include "qtui/theme.h"
#include "testing/check.h"
#include "ui/installrow/installrow.h"
#include "ui/panes/logpane.h"
#include "ui/panes/metricspane.h"
#include "ui/panes/validationpane.h"

namespace engine = gps::engine;
using gps::testing::Contains;
using gps::ui::LogPane;
using gps::ui::MetricsPane;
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

  GPS_CHECK_EQ(validation->Install().Command(), "");

  std::puts("-- what is not installed: the command, and a button copies it");
  v.report.absent = gps::os::NotInstalled({"x264enc", "avdec_h264"}, {});
  validation->Show(v);
  GPS_CHECK(validation->Install().isVisible());
  Shoot(*validation, "panes-install");
  validation->Install().Button()->click();
  GPS_CHECK_EQ(QApplication::clipboard()->text().toStdString(),
               "sudo apt install gstreamer1.0-plugins-ugly gstreamer1.0-libav");
  v.report.absent.clear();
  validation->Show(v);
  GPS_CHECK(!validation->Install().isVisible());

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
  GPS_CHECK(tree->topLevelItem(4)->text(2) ==
            "its output goes nowhere: click the + beside it, or link it");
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
  std::puts("-- metrics: a row an element, the chart its trends");
  MetricsPane metrics;
  metrics.resize(900, 460);
  metrics.show();
  GPS_CHECK_EQ(metrics.rows(), 0);
  gps::doc::Trend trend;
  for (int i = 1; i <= 40; ++i) {
    engine::ElementMetrics a;
    a.element = "videotestsrc_0";
    a.processing_ms = 1 + (i % 7) * 0.3;
    a.output_buffers = 7;
    engine::ElementMetrics b;
    b.element = "x264enc_1";
    b.processing_ms = 4 + (i % 5);
    b.drop_rate_percent = 0;
    trend.Add(engine::MetricsSample{250.0 * i, {a, b}});
  }
  metrics.Show(trend);
  GPS_CHECK_EQ(metrics.rows(), 2);
  auto* table = metrics.findChild<QTableWidget*>();
  const auto column = [table](std::string_view name) {
    for (int c = 0; c < table->columnCount(); ++c) {
      if (table->horizontalHeaderItem(c)->text().toStdString() == name) {
        return c;
      }
    }
    return -1;
  };
  const auto cell = [&](int row, std::string_view name) {
    return table->item(row, column(name))->text().toStdString();
  };
  GPS_CHECK_EQ(cell(0, NameOf(gps::doc::Metric::kOutputRate)), "28");
  GPS_CHECK_EQ(cell(0, "QoS processed"), "—");
  GPS_CHECK_EQ(cell(1, "QoS processed"), "0");
  // No element knows its age; processing is known.
  GPS_CHECK(table->isColumnHidden(column(NameOf(gps::doc::Metric::kAge))));
  GPS_CHECK(
      !table->isColumnHidden(column(NameOf(gps::doc::Metric::kProcessing))));
  std::puts("-- metrics: a chart a number watched, a chip an element");
  GPS_CHECK(metrics.Watched().size() == 2U);  // throughput, processing
  GPS_CHECK_EQ(metrics.findChildren<QToolButton*>("ElementChip").size(), 2);
  for (auto* chip : metrics.findChildren<QToolButton*>("MetricChip")) {
    GPS_CHECK(chip->toolTip().size() > 40);  // what the number tells
    if (chip->text() == "Dropped") chip->click();
  }
  GPS_CHECK(metrics.Watched().size() == 3U);
  GPS_CHECK(metrics.Watched().back() == gps::doc::Metric::kDrop);
  metrics.Highlight("x264enc_1");
  Shoot(metrics, "panes-metrics");
  {  // the mouse over a chart: that time's values
    QWidget* chart = metrics.findChild<QWidget*>("Chart");
    GPS_CHECK(chart != nullptr);
    const QPointF at(chart->width() / 2.0, chart->height() / 2.0);
    QMouseEvent move(QEvent::MouseMove, at, chart->mapToGlobal(at),
                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(chart, &move);
    QApplication::processEvents();
    Shoot(metrics, "panes-metrics-hover");
  }
  metrics.Draw("x264enc_1", false);  // its line off every chart
  for (auto* chip : metrics.findChildren<QToolButton*>("ElementChip")) {
    GPS_CHECK_EQ(chip->isChecked(), chip->text() != "x264enc_1");
  }
  metrics.Watch(gps::doc::Metric::kDrop, false);
  GPS_CHECK(metrics.Watched().size() == 2U);
  metrics.Clear();
  GPS_CHECK_EQ(metrics.rows(), 0);
  return gps::testing::Finish("panes_test");
}
