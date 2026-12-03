// boundaryports.h – the pads an exported module offers its host, found in the flattened graph.
#pragma once

#include <QString>
#include <vector>

#include "graph.h"

namespace moduleexport {

struct BoundaryPort {
    QString name;
    QString element;
    QString pad;
    bool isSink = false;
    QString caps;
};

// The pads of the flattened graph that the exported module offers to its host: its appsrc and appsink ends.
std::vector<BoundaryPort> collectBoundaryPorts(const gps::Graph& originalGraph, const gps::Graph& flatGraph);

}  // namespace moduleexport
