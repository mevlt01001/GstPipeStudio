// moduledocs.cpp – see moduledocs.h.
#include "moduledocs.h"

#include "cescape.h"

namespace moduleexport {

QString generateExampleHost(const PipelineExportOptions& opts) {
    return QString(
               "#include \"gps_runtime/pipeline.hpp\"\n\n"
               "#include <iostream>\n\n"
               "int main(int argc, char** argv) {\n"
               "    const std::string soPath = (argc > 1) ? argv[1] : \"./lib%1.so\";\n"
               "    std::string err;\n"
               "    auto pipe = gps::runtime::Pipeline::open(soPath, &err);\n"
               "    if (!pipe) {\n"
               "        std::cerr << \"Open failed: \" << err << \"\\n\";\n"
               "        return 1;\n"
               "    }\n"
               "    std::cout << \"Loaded \" << pipe->manifest().name << \" v\" << pipe->manifest().version << \"\\n\";\n"
               "    if (!pipe->start(&err)) {\n"
               "        std::cerr << \"Start failed: \" << err << \"\\n\";\n"
               "        return 1;\n"
               "    }\n"
               "    if (!pipe->waitForEos(10000, &err)) {\n"
               "        std::cerr << \"Wait EOS: \" << err << \"\\n\";\n"
               "    }\n"
               "    pipe->stop();\n"
               "    return 0;\n"
               "}\n")
        .arg(opts.moduleName);
}

QString generateIntegrationDoc(const gps::Graph& flatGraph, const std::vector<BoundaryPort>& ports,
                               const PipelineExportOptions& opts) {
    QString doc;
    doc += QString("# %1 — Compiled Pipeline Integration Guide\n\n").arg(opts.moduleName);
    doc += QString("- **Shared Library:** `lib%1.so`\n").arg(opts.moduleName);
    doc += QString("- **Version:** `%1`\n").arg(opts.version);
    if (!opts.description.isEmpty()) doc += QString("- **Description:** %1\n").arg(opts.description);
    doc += "\n## Exposed Parameters\n\n";
    if (flatGraph.exposed.empty()) {
        doc += "_None_\n\n";
    } else {
        doc += "| Name | Target Element | Property |\n| --- | --- | --- |\n";
        for (const auto& p : flatGraph.exposed) {
            doc += QString("| `%1` | `%2` | `%3` |\n")
                       .arg(QString::fromStdString(p.name), QString::fromStdString(p.element),
                            QString::fromStdString(p.property));
        }
        doc += "\n";
    }

    doc += "## Boundary Ports\n\n";
    if (ports.empty()) {
        doc += "_None (self-contained pipeline)_\n\n";
    } else {
        doc += "| Port Name | Direction | Element.Pad | Caps |\n| --- | --- | --- | --- |\n";
        for (const auto& port : ports) {
            doc += QString("| `%1` | `%2` | `%3.%4` | `%5` |\n")
                       .arg(port.name, port.isSink ? "sink (input)" : "src (output)", port.element, port.pad,
                            port.caps.isEmpty() ? "ANY" : port.caps);
        }
        doc += "\n";
    }

    doc += "## C++ Host Usage (`gps::runtime::Pipeline`)\n\n```cpp\n";
    doc += QString("auto pipe = gps::runtime::Pipeline::open(\"./lib%1.so\", &err);\n").arg(opts.moduleName);
    for (const auto& p : flatGraph.exposed) {
        doc += QString("// pipe->setParam(\"%1\", \"<value>\", &err);\n").arg(QString::fromStdString(p.name));
    }
    doc += "pipe->start(&err);\npipe->waitForEos(10000, &err);\npipe->stop();\n```\n\n";
    doc += "Build `example_host.cpp`:\n```sh\n";
    doc += "g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl -lpthread -o example_host\n";
    doc += QString("./example_host ./lib%1.so\n```\n\n").arg(opts.moduleName);

    doc += "## Native GStreamer Plugin Usage\n\n```sh\n";
    doc += QString("GST_PLUGIN_PATH=. gst-inspect-1.0 %1\n").arg(opts.moduleName);
    doc += QString("GST_PLUGIN_PATH=. gst-launch-1.0 %1\n```\n\n").arg(opts.moduleName);

    doc += "## Host UI Team Integration Prompt\n\n```text\n";
    doc += QString("Integrate the compiled GStreamer/DeepStream pipeline `lib%1.so` into our host application using "
                   "`include/gps_runtime/pipeline.hpp` (class `gps::runtime::Pipeline`).\n"
                   "1. Load `./lib%1.so` via `gps::runtime::Pipeline::open(...)`.\n")
               .arg(opts.moduleName);
    if (!flatGraph.exposed.empty()) {
        doc += "2. Bind UI controls to these exposed parameters via `setParam(name, value)` / `getParam(name)`:\n";
        for (const auto& p : flatGraph.exposed) {
            doc += QString("   - %1 (%2.%3)\n")
                       .arg(QString::fromStdString(p.name), QString::fromStdString(p.element),
                            QString::fromStdString(p.property));
        }
    } else {
        doc += "2. No exposed parameters are required; call `start()`, `pause()`, `stop()`, and `metrics()`.\n";
    }
    if (!ports.empty()) {
        doc += "3. Wire boundary I/O ports:\n";
        for (const auto& port : ports) {
            doc += QString("   - %1 (%2): %3\n")
                       .arg(port.name, port.isSink ? "pushFrame" : "setFrameCallback",
                            port.caps.isEmpty() ? "ANY" : port.caps);
        }
    }
    doc += "```\n";
    return doc;
}

}  // namespace moduleexport
