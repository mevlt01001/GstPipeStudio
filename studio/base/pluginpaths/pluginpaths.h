// pluginpaths.h – where the custom plugins and their built libraries live, and the GStreamer search path that includes them.
#pragma once

#include <QProcessEnvironment>
#include <QString>

namespace PluginPaths {

QString root();
QString binaries();
// Empty when there are no managed binaries. Otherwise includes the inherited GStreamer search path.
QString searchPath(const QProcessEnvironment& environment);

}  // namespace PluginPaths
