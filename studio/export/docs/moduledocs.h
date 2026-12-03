// moduledocs.h – what ships beside an exported module: an example host program and the integration guide.
#pragma once

#include <QString>
#include <vector>

#include "boundaryports.h"
#include "graph.h"

namespace moduleexport {

QString generateExampleHost(const QString& moduleName);
QString generateIntegrationDoc(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports,
                               const QString& moduleName, const QString& version, const QString& description);

}  // namespace moduleexport
