// moduledocs.h – what ships beside an exported module: an example host program and the integration guide.
#pragma once

#include <QString>
#include <vector>

#include "boundaryports.h"
#include "graph.h"
#include "ipipelineexporter.h"

namespace moduleexport {

QString generateExampleHost(const PipelineExportOptions& opts);
QString generateIntegrationDoc(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports,
                               const PipelineExportOptions& opts);

}  // namespace moduleexport
