#include "pluginpaths.h"

#include <QDir>

QString PluginPaths::binaries(const QString& pluginsDir) {
    return pluginsDir.isEmpty() ? QString() : QDir(pluginsDir).filePath(".bin");
}

QString PluginPaths::searchPath(const QString& pluginsDir, const QProcessEnvironment& environment) {
    const QString binDir = binaries(pluginsDir);
    if (binDir.isEmpty()) return {};
    const QDir directory(binDir);
    if (directory.entryList({"libgst*.so"}, QDir::Files).isEmpty()) return {};
    QStringList paths{directory.absolutePath()};
    // GStreamer uses the unversioned variable only when the versioned one is unset.
    const auto inherited = environment.value("GST_PLUGIN_PATH_1_0", environment.value("GST_PLUGIN_PATH"));
    paths.append(inherited.split(QDir::listSeparator(), Qt::SkipEmptyParts));
    paths.removeDuplicates();
    return paths.join(QDir::listSeparator());
}
