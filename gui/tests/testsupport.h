// testsupport.h – small helpers shared by the GUI tests. They wait for the asynchronous helpers.
#pragma once

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "appservices.h"
#include "projecttarget.h"
#include "controller.h"
#include "settings.h"
#include "theme.h"

namespace support {

// Screenshots go to $GPS_SHOT_DIR when it is set, else to the folder CMake compiled in.
inline QString shotDir() {
    const QString dir = qEnvironmentVariable("GPS_SHOT_DIR", GPS_SHOT_DIR);
    QDir().mkpath(dir);
    return dir;
}

inline Settings& testSettings() {
    static Settings instance;
    return instance;
}

// Window size and splitter state go to a temporary place, never to the user's real settings.
inline void isolateSettings() {
    testSettings().clear();
}

inline HelperPaths makeHelperPaths(const QString& binDir = qEnvironmentVariable("GPS_BIN_DIR"),
                                   const QString& pluginsDir = {}) {
    HelperPaths h;
    h.binDir = binDir;
    h.gstInspect = QStandardPaths::findExecutable("gst-inspect-1.0", binDir.isEmpty() ? QStringList{} : QStringList{binDir});
    h.pluginsDir = pluginsDir;
    return h;
}

inline StudioConfig makeTestConfig(const QString& userRoot = {}, const QString& binDir = qEnvironmentVariable("GPS_BIN_DIR")) {
    static QTemporaryDir fallbackUser;
    StudioConfig cfg;
    const QString root = userRoot.isEmpty() ? fallbackUser.path() : userRoot;
    cfg.paths = AppPaths::under(root);
    cfg.paths.documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    cfg.helpers = makeHelperPaths(binDir, cfg.paths.plugins);
    const QString cmake = QStandardPaths::findExecutable("cmake");
    const QString pkgConfig = QStandardPaths::findExecutable("pkg-config");
    const QString cxx = QStandardPaths::findExecutable("c++");
    const QString ninja = QStandardPaths::findExecutable("ninja");
    cfg.pluginToolchain = {cmake, pkgConfig, cxx, ninja, {}, GPS_ELEMENT_SDK_BUILD_DIR, cfg.helpers};
    cfg.exportToolchain = {cmake, ninja, {}};
    return cfg;
}

inline bool waitFor(const std::function<bool()>& condition, int ms = 10000) { return QTest::qWaitFor(condition, ms); }

// The services of the test process, as main() has one: the catalog is loaded once, from the gps-inspect GPS_BIN_DIR
// names when it is first asked for.
inline AppServices& services() {
    static AppServices* shared = [] {
        auto* made = new AppServices(makeTestConfig(), testSettings(), qApp);
        made->catalog().load();
        waitFor([made] { return made->catalog().loaded(); }, 30000);
        return made;
    }();
    return *shared;
}

// The services a test's Controller was made with: the test composed them, so it knows they are AppServices.
inline AppServices& servicesOf(const Controller& c) { return static_cast<AppServices&>(c.context()); }

// The application's folders (the template library among them) go below folder, or back to the real ones when it is
// empty; the shared library reads its new folder at once.
inline void useUserDir(const QString& folder) {
    static QTemporaryDir defaultDir;
    const QString root = folder.isEmpty() ? defaultDir.path() : folder;
    AppPaths paths = AppPaths::under(root);
    paths.documents = services().paths().documents;
    services().setPaths(paths);
}

inline void useBinDir(const QString& dir) {
    const HelperPaths h = makeHelperPaths(dir);
    services().setBinDir(h.binDir, h.gstInspect);
}

// A Controller over the shared services. The library is read again, so a test starts from what its folder holds.
inline std::unique_ptr<Controller> makeController() {
    auto c = std::make_unique<Controller>(services());
    c->setUpdateTimeoutMs(5000);
    services().library().reload();
    services().plugins().reload();
    return c;
}

// The window shows the state it was asked to show: it refreshes its commands and status once per turn of the event loop.
inline void refreshed() { QCoreApplication::processEvents(); }

// Nothing running in the document any more, and the window showing it.
inline bool settle(Controller& c) {
    const bool done = waitFor([&] { return !c.busy(); });
    refreshed();
    return done;
}

// Save as a project conf at path, as File > Save as does.
inline SaveResult saveAs(Controller& c, const QString& path) {
    return c.saveAs(servicesOf(c).projectTarget(path));
}
// Whether a save wrote; why not goes to the test's output.
inline bool saved(const SaveResult& r) {
    if (!r.ok) qWarning() << r.error;
    return r.ok;
}

inline const ElementInfo* need(Controller& c, const QString& factory) {
    const ElementInfo* found = nullptr;
    bool done = false;
    servicesOf(c).catalog().fetchInfo(factory, &c, [&](const ElementInfo* i) {
        found = i;
        done = true;
    });
    waitFor([&] { return done; });
    return found;
}

// Each helper below returns the name of the new element, or "" when the edit was refused.
inline QString addSource(Controller& c, const QString& factory, const ElementEdit& edit = {}) {
    need(c, factory);
    if (!c.addElement(factory, edit)) return QString();
    settle(c);
    return QString::fromStdString(c.plan().elements.back().name);
}

inline QString addAfter(Controller& c, const QString& element, const QString& pad, const QString& factory,
                        const QString& sinkPad = "sink", const ElementEdit& edit = {}) {
    need(c, factory);
    if (!c.addAfter(element, pad, factory, sinkPad, edit)) return QString();
    settle(c);
    return QString::fromStdString(c.plan().elements.back().name);
}

// Save as template, as the Properties tab finishes it: the selection becomes a template of that name with no
// parameters, written to the library and collapsed. False (and why, in the test's output) when it was refused.
inline bool saveTemplate(Controller& c, const QString& name, const QStringList& elements) {
    const QString id = c.beginTemplate(elements);
    if (id.isEmpty()) return false;
    QString error;
    if (!c.finishTemplate(id, name, {}, &error)) {
        qWarning() << error;
        c.cancelTemplate(id);
        return false;
    }
    c.setTemplateExpanded(id, false);
    return true;
}

// Whether a copy on the canvas is older than its library template.
inline bool holdsOlderTemplates(Controller& c) {
    for (const gps::TemplateInstance& t : c.plan().instances) {
        if (servicesOf(c).library().isNewer(QString::fromStdString(t.templateName), t.revision)) return true;
    }
    return false;
}

inline ElementEdit withProps(const gps::Props& props) {
    ElementEdit e;
    e.props = props;
    return e;
}

}  // namespace support
