// modulesource.h – the C++ source of an exported module, one translation unit put together in order: the graph as tables
// (moduletables), the code that builds them into a bin (modulebin) and its two personalities (moduleabi, moduleplugin).
#pragma once

#include <QString>
#include <vector>

#include "boundaryports.h"
#include "graph.h"

namespace moduleexport {

QString generateModuleSource(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports,
                             const QString& moduleName, const QString& version, const QString& description);

}  // namespace moduleexport
