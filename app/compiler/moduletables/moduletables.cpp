// moduletables.cpp – see moduletables.h.
#include "moduletables.h"

#include "cescape.h"

namespace moduleexport {

QString moduleTables(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports) {
    QString s;
    // Static graph metadata
    s += "struct PropKV { const char* key; const char* value; };\n";
    s += "struct ReqPad { const char* tmpl; int count; };\n";
    s += "struct ElemDesc {\n";
    s += "    const char* name;\n";
    s += "    const char* factory;\n";
    s += "    const PropKV* props;\n";
    s += "    size_t prop_count;\n";
    s += "    const ReqPad* req_srcs;\n";
    s += "    size_t req_src_count;\n";
    s += "};\n";
    s += "struct LinkDesc {\n";
    s += "    const char* src_elem;\n";
    s += "    const char* src_pad;\n";
    s += "    const char* sink_elem;\n";
    s += "    const char* sink_pad;\n";
    s += "    const char* caps;\n";
    s += "};\n";
    s += "struct PortMeta {\n";
    s += "    const char* name;\n";
    s += "    const char* elem;\n";
    s += "    const char* pad;\n";
    s += "    GpsRuntimePortDirection direction;\n";
    s += "    const char* caps;\n";
    s += "};\n\n";

    // Emit element property and request pad arrays
    for (size_t i = 0; i < flatGraph.elements.size(); ++i) {
        const auto& el = flatGraph.elements[i];
        if (!el.props.empty()) {
            s += QString("const PropKV kElemProps_%1[] = {\n").arg(i);
            for (const auto& kv : el.props) {
                s += QString("    {%1, %2},\n").arg(cEscape(kv.first), cEscape(kv.second));
            }
            s += "};\n";
        }
        if (!el.requestSrc.empty()) {
            s += QString("const ReqPad kElemReqSrc_%1[] = {\n").arg(i);
            for (const auto& rq : el.requestSrc) {
                s += QString("    {%1, %2},\n").arg(cEscape(rq.first)).arg(rq.second);
            }
            s += "};\n";
        }
    }

    s += "const ElemDesc kElements[] = {\n";
    for (size_t i = 0; i < flatGraph.elements.size(); ++i) {
        const auto& el = flatGraph.elements[i];
        const QString propsPtr = el.props.empty() ? "nullptr" : QString("kElemProps_%1").arg(i);
        const QString reqPtr = el.requestSrc.empty() ? "nullptr" : QString("kElemReqSrc_%1").arg(i);
        s += QString("    {%1, %2, %3, %4, %5, %6},\n")
                 .arg(cEscape(el.name), cEscape(el.factory), propsPtr)
                 .arg(el.props.size())
                 .arg(reqPtr)
                 .arg(el.requestSrc.size());
    }
    s += "};\n";
    s += QString("constexpr size_t kElementCount = %1;\n\n").arg(flatGraph.elements.size());

    s += "const LinkDesc kLinks[] = {\n";
    for (const auto& l : flatGraph.links) {
        s += QString("    {%1, %2, %3, %4, %5},\n")
                 .arg(cEscape(l.srcElement), cEscape(l.srcPad), cEscape(l.sinkElement), cEscape(l.sinkPad), cEscape(l.caps));
    }
    s += "};\n";
    s += QString("constexpr size_t kLinkCount = %1;\n\n").arg(flatGraph.links.size());

    if (!flatGraph.exposed.empty()) {
        s += "const GpsRuntimeParamDesc kParams[] = {\n";
        for (const auto& p : flatGraph.exposed) {
            std::string defVal;
            if (const auto* el = flatGraph.find(p.element)) {
                auto it = el->props.find(p.property);
                if (it != el->props.end()) defVal = it->second;
            }
            s += QString("    {%1, %2, %3, GPS_PARAM_STRING, %4},\n")
                     .arg(cEscape(p.name), cEscape(p.element), cEscape(p.property), cEscape(defVal));
        }
        s += "};\n";
    } else {
        s += "const GpsRuntimeParamDesc* kParams = nullptr;\n";
    }
    s += QString("constexpr size_t kParamCount = %1;\n\n").arg(flatGraph.exposed.size());

    if (!ports.empty()) {
        s += "const GpsRuntimePortDesc kPorts[] = {\n";
        for (const auto& port : ports) {
            s += QString("    {%1, %2, %3},\n")
                     .arg(cEscape(port.name), port.isSink ? "GPS_PORT_SINK" : "GPS_PORT_SRC", cEscape(port.caps));
        }
        s += "};\n";
        s += "const PortMeta kPortMeta[] = {\n";
        for (const auto& port : ports) {
            s += QString("    {%1, %2, %3, %4, %5},\n")
                     .arg(cEscape(port.name), cEscape(port.element), cEscape(port.pad),
                          port.isSink ? "GPS_PORT_SINK" : "GPS_PORT_SRC", cEscape(port.caps));
        }
        s += "};\n";
    } else {
        s += "const GpsRuntimePortDesc* kPorts = nullptr;\n";
        s += "const PortMeta* kPortMeta = nullptr;\n";
    }
    s += QString("constexpr size_t kPortCount = %1;\n\n").arg(ports.size());
    return s;
}

}  // namespace moduleexport
