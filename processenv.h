// processenv.h – reads user folders, settings, tool paths and timings from the host environment for the root programs.
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QtGlobal>
#include <limits>

#include "appservices.h"
#include "mcpclientinstaller.h"
#include "runtime.h"

namespace gps {

inline int positiveMilliseconds(const char* name, int fallback, int maximum = std::numeric_limits<int>::max()) {
    bool valid = false;
    const int value = qEnvironmentVariableIntValue(name, &valid);
    return valid && value > 0 && value <= maximum ? value : fallback;
}

inline AppPaths readAppPaths(const QString& auditOverride = {}) {
    const QString userDir = qEnvironmentVariable("GPS_USER_DIR");
    const QString envAudit = qEnvironmentVariable("GPS_MCP_AUDIT_DIR");
    const QString audit = !auditOverride.isEmpty() ? auditOverride : envAudit;
    AppPaths paths = userDir.isEmpty()
                         ? AppPaths::fromBases(QStandardPaths::writableLocation(QStandardPaths::StateLocation),
                                               QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), audit)
                         : AppPaths::under(userDir, audit);
    paths.documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return paths;
}

inline StudioConfig readStudioConfig(const QString& sdkBuildDir, const QString& auditOverride = {}) {
    StudioConfig config;
    config.paths = readAppPaths(auditOverride);

    config.helpers.binDir = qEnvironmentVariable("GPS_BIN_DIR");
    config.helpers.gstInspect = QStandardPaths::findExecutable(
        "gst-inspect-1.0", config.helpers.binDir.isEmpty() ? QStringList{} : QStringList{config.helpers.binDir});
    config.helpers.pluginsDir = config.paths.plugins;

    config.timing.validationDebounceMs =
        positiveMilliseconds("GPS_VALIDATION_DEBOUNCE_MS", config.timing.validationDebounceMs);
    config.timing.validationTimeoutMs =
        positiveMilliseconds("GPS_UPDATE_TIMEOUT_MS", config.timing.validationTimeoutMs, gps::kMaxTimeoutMs);
    config.timing.backupDelayMs = positiveMilliseconds("GPS_BACKUP_DELAY_MS", config.timing.backupDelayMs);

    const QString cmake = QStandardPaths::findExecutable("cmake");
    const QString pkgConfig = QStandardPaths::findExecutable("pkg-config");
    const QString cxx = QStandardPaths::findExecutable("c++");
    const QString ninja = QStandardPaths::findExecutable("ninja");

    config.pluginToolchain = {
        cmake, pkgConfig, cxx, ninja, qEnvironmentVariable("GPS_ELEMENT_SDK_DIR"), sdkBuildDir, config.helpers};
    config.exportToolchain = {cmake, ninja, qEnvironmentVariable("GPS_RUNTIME_SDK_DIR")};
    config.userName = qEnvironmentVariable("USER", qEnvironmentVariable("LOGNAME"));
    return config;
}

inline Settings makeDiskSettings() {
    QSettings disk;
    Settings::Data initial;
    initial.defaultProjectsLocation = QDir::home().filePath("workspace/GstPipeStudio");
    initial.projectsLocation = disk.value("projects/location").toString();
    initial.recentFiles = disk.value("recentFiles").toStringList();
    initial.lastDir = disk.value("lastDir").toString();
    initial.session = {disk.value("session/tabs").toStringList(), disk.value("session/backups").toStringList(),
                       disk.value("session/front").toInt()};
    initial.windowGeometry = disk.value("window/geometry").toByteArray();
    initial.windowState = disk.value("window/state").toByteArray();
    initial.linkRouting = disk.value("view/linkStyle").toString() == "rightAngles" ? layout::Routing::RightAngles
                                                                                   : layout::Routing::Curves;
    initial.lightTheme = disk.value("view/lightTheme", false).toBool();
    initial.autoAlign = disk.value("view/autoAlign", false).toBool();
    initial.onboardingCompleted = disk.value("app/onboardingCompleted", false).toBool();

    return Settings(std::move(initial), [](const Settings::Data& data) {
        QSettings out;
        if (data.projectsLocation.isEmpty()) out.remove("projects/location");
        else out.setValue("projects/location", data.projectsLocation);
        out.setValue("recentFiles", data.recentFiles);
        out.setValue("lastDir", data.lastDir);
        out.setValue("session/tabs", data.session.tabs);
        out.setValue("session/backups", data.session.backups);
        out.setValue("session/front", data.session.front);
        out.setValue("window/geometry", data.windowGeometry);
        out.setValue("window/state", data.windowState);
        out.setValue("view/linkStyle", data.linkRouting == layout::Routing::RightAngles ? "rightAngles" : "curves");
        out.setValue("view/lightTheme", data.lightTheme);
        out.setValue("view/autoAlign", data.autoAlign);
        out.setValue("app/onboardingCompleted", data.onboardingCompleted);
    });
}

inline QString findAgentPluginDir(const QString& compiledPluginDir = {}) {
    auto valid = [](const QString& path) {
        return !path.isEmpty() && QFileInfo::exists(QDir(path).filePath("plugin.json"));
    };
    const QString env = qEnvironmentVariable("GPS_AGENT_PLUGIN_DIR");
    if (valid(env)) return QDir(env).absolutePath();
    if (QCoreApplication::instance()) {
        const QString installed =
            QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../agent_plugin/gstpipestudio");
        if (valid(installed)) return installed;
    }
    if (valid(compiledPluginDir)) return QDir(compiledPluginDir).absolutePath();
    return {};
}

inline McpClientEnv readMcpClientEnv(const QString& homeOverride = {}, const QString& compiledPluginDir = {}) {
    McpClientEnv env;
    env.home = homeOverride.isEmpty() ? QDir::homePath() : QDir(homeOverride).absolutePath();
    env.agentPluginDir = findAgentPluginDir(compiledPluginDir);
    const QFileInfo sibling(QDir(QCoreApplication::applicationDirPath()).filePath("gps-mcp"));
    env.defaultCommand =
        (sibling.isFile() && sibling.isExecutable()) ? sibling.absoluteFilePath()
                                                     : QStandardPaths::findExecutable("gps-mcp");
    env.claudeOnPath = homeOverride.isEmpty() && !QStandardPaths::findExecutable("claude").isEmpty();
    env.codexOnPath = homeOverride.isEmpty() && !QStandardPaths::findExecutable("codex").isEmpty();
    return env;
}

}  // namespace gps
