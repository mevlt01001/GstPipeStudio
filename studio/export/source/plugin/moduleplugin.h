// moduleplugin.h – the second personality of an exported module: a native GStreamer plugin whose element is the bin.
#pragma once

#include <QString>


namespace moduleexport {

QString modulePluginSource(const QString& moduleName, const QString& version, const QString& description);

}  // namespace moduleexport
