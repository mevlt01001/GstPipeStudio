// moduleabi.h – the first personality of an exported module: the runtime_sdk C99 ABI (gps_pipeline_get_module_v1) around the bin.
#pragma once

#include <QString>


namespace moduleexport {

QString moduleAbiSource(const QString& moduleName, const QString& version);

}  // namespace moduleexport
