// moduleplugin.h – the second personality of an exported module: a native GStreamer plugin whose element is the bin.
#pragma once

#include <QString>

#include "ipipelineexporter.h"

namespace moduleexport {

QString modulePluginSource(const PipelineExportOptions& opts);

}  // namespace moduleexport
