// moduletables.h – the pipeline of an exported module as C tables: its elements, links, parameters and ports.
#pragma once

#include <QString>
#include <vector>

#include "boundaryports.h"
#include "graph.h"

namespace moduleexport {

// The tables the generated code builds its bin from (moduleexport's modulebin).
QString moduleTables(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports);

}  // namespace moduleexport
