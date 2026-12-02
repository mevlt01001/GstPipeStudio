// boundaryports.cpp – see boundaryports.h.
#include "boundaryports.h"

#include <QSet>
#include <map>
#include <string>

namespace moduleexport {

std::vector<BoundaryPort> collectBoundaryPorts(const gps::Graph& originalGraph, const gps::Graph& flatGraph) {
    std::map<std::string, std::vector<gps::Pad>> padsByElem;
    for (const auto& el : originalGraph.elements) {
        if (!el.pads.empty()) padsByElem[el.name] = el.pads;
    }

    std::vector<BoundaryPort> ports;
    QSet<QString> usedNames;
    auto uniquePortName = [&](const QString& base) {
        QString candidate = base;
        int n = 1;
        while (usedNames.contains(candidate)) candidate = base + "_" + QString::number(n++);
        usedNames.insert(candidate);
        return candidate;
    };

    for (const auto& el : flatGraph.elements) {
        auto it = padsByElem.find(el.name);
        if (it == padsByElem.end()) continue;
        for (const auto& pad : it->second) {
            const QString caps = QString::fromStdString(pad.negotiatedCaps.empty() ? pad.templateCaps : pad.negotiatedCaps);
            if (pad.direction == gps::Pad::Direction::Sink && pad.presence == gps::Pad::Presence::Always) {
                if (flatGraph.linkInto(el.name, pad.identity) < 0) {
                    const QString base = QString::fromStdString(el.name + "_" + pad.identity);
                    ports.push_back({uniquePortName(base), QString::fromStdString(el.name),
                                     QString::fromStdString(pad.identity), true, caps});
                }
            } else if (pad.direction == gps::Pad::Direction::Source && pad.presence != gps::Pad::Presence::Request) {
                if (flatGraph.linkFrom(el.name, pad.identity) < 0) {
                    const QString base = QString::fromStdString(el.name + "_" + pad.identity);
                    ports.push_back({uniquePortName(base), QString::fromStdString(el.name),
                                     QString::fromStdString(pad.identity), false, caps});
                }
            }
        }
    }
    return ports;
}

}  // namespace moduleexport
