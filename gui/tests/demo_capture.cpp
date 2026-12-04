// Capture a repeatable UI walkthrough with real GStreamer helpers and test sources.
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QTabWidget>
#include <QtTest>
#include "canvasscene.h"
#include "canvasview.h"
#include "mainwindow.h"
#include "panels.h"
#include "telemetrypanel.h"
#include "testsupport.h"
#include "aboutdialog.h"
#include "pipelinefiledialog.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    support::isolateSettings();
    Theme::apply(app);
    auto controller = support::makeController();
    MainWindow window(support::servicesOf(*controller), controller.get());
    window.resize(1280, 760); window.show();
    const QString output = qEnvironmentVariable("GPS_DEMO_DIR", "/tmp/gpspipestudio-demo");
    QDir().mkpath(output);
    int frame = 0;
    auto capture = [&](int count) {
        for (int i = 0; i < count; ++i) {
            QTest::qWait(100);
            window.grab().save(QString("%1/%2.png").arg(output).arg(frame++, 4, 10, QChar('0')));
        }
    };
    capture(12);
    const QString source = support::addSource(*controller, "videotestsrc", support::withProps({{"is-live", "true"}}));
    if (source.isEmpty()) return 2;
    window.scene()->rebuild(); window.view()->fitAll(); capture(12);
    const QString queue = support::addAfter(*controller, source, "src", "queue");
    if (queue.isEmpty()) return 3;
    window.scene()->rebuild(); window.view()->fitAll(); capture(12);
    const QString slow = support::addAfter(*controller, queue, "src", "identity", "sink", support::withProps({{"sleep-time", "80000"}}));
    if (slow.isEmpty()) return 4;
    window.scene()->rebuild(); window.view()->fitAll(); capture(12);
    const QString sink = support::addAfter(*controller, slow, "src", "fakesink", "sink",
                                           support::withProps({{"sync", "true"}, {"qos", "true"}, {"max-lateness", "1000000"}}));
    if (sink.isEmpty() || !controller->result().complete()) return 5;
    window.scene()->rebuild(); window.view()->fitAll(); capture(12);
    QSignalSpy aligned(&controller->canvasLayout(), &CanvasLayout::aligned);
    if (!controller->niceAlign() || !aligned.wait(30000)) return 6;
    QTest::qWait(400);
    window.scene()->rebuild(); window.view()->fitAll(); capture(14);
    auto* panel = window.findChild<TelemetryPanel*>("telemetryPanel");
    if (!panel) return 7;
    window.panels()->show(panel);
    if (!controller->startMonitoring()) return 8;
    capture(20);
    panel->findChild<QComboBox*>("monitorElement")->setCurrentText(queue);
    panel->findChild<QComboBox*>("monitorMetric")->setCurrentIndex(3);
    capture(20);
    controller->stopMonitoring();
    support::waitFor([&] { return !controller->monitoring(); }, 4000);
    AboutDialog about(support::servicesOf(*controller).environment().result().statusText(), &window);
    about.show(); QTest::qWait(200); about.grab().save(output + "/../about.png"); about.close();
    PipelineFileDialog picker(&window, false, "/workspace/examples/monitoring",
                              support::servicesOf(*controller).paths().documents);
    picker.show(); QTest::qWait(200); picker.grab().save(output + "/../files.png"); picker.close();
    return frame == 114 ? 0 : 9;
}
