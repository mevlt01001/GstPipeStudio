// modulesource.h – the C++ source of an exported module: the flattened graph as tables and the runtime ABI around them.
#pragma once

#include <QString>
#include <vector>

#include "boundaryports.h"
#include "graph.h"
#include "ipipelineexporter.h"

namespace moduleexport {

QString generateModuleSource(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports,
                             const PipelineExportOptions& opts);

}  // namespace moduleexport
