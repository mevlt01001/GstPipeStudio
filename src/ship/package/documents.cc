// documents.cc – see documents.h.
// SPDX-License-Identifier: MIT
#include "ship/package/documents.h"

#include <cstddef>
#include <string>
#include <vector>

#include "doc/privacy/privacy.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "ship/manifest/manifest.h"

namespace gps::ship {
namespace {

// A text inside a Markdown table's cell, as code; "" stays empty.
std::string Code(const std::string& text) {
  if (text.empty()) return "";
  std::string out = "`";
  for (const char c : text) {
    if (c == '|') out += '\\';
    out += c == '\n' || c == '\r' ? ' ' : c;
  }
  return out + "`";
}

std::string Row(const std::vector<std::string>& cells) {
  std::string out = "|";
  for (const std::string& cell : cells) out += " " + cell + " |";
  return out + "\n";
}

}  // namespace

doc::Shareable ShownOf(const model::Plan& plan) {
  model::Graph graph;
  for (const model::Plan::Element& e : plan.elements) {
    graph.Add(model::Graph::Element{e.name, e.factory, "", e.props, {}, {}});
  }
  for (const model::Plan::Link& l : plan.links) {
    graph.Add(model::Graph::Link{l.src, l.sink, l.caps, l.sink_pad_props});
  }
  return doc::WithoutPrivate(graph);
}

Manifest VisibleManifest(Manifest m, const doc::Shareable& shown) {
  for (Param& p : m.params) {
    if (const model::Graph::Element* e = shown.graph.Find(p.element)) {
      const auto written = e->props.find(p.property);
      if (written != e->props.end()) p.default_value = written->second;
    }
  }
  return m;
}

std::string ExampleText(const std::string& name) {
  return "#include \"gps_runtime/pipeline.hpp\"\n\n"
         "#include <iostream>\n\n"
         "int main(int argc, char** argv) {\n"
         "    const std::string soPath = (argc > 1) ? argv[1] : \"./lib" +
         name +
         ".so\";\n"
         "    std::string err;\n"
         "    auto pipe = gps::runtime::Pipeline::open(soPath, &err);\n"
         "    if (!pipe) {\n"
         "        std::cerr << \"Open failed: \" << err << \"\\n\";\n"
         "        return 1;\n"
         "    }\n"
         "    std::cout << \"Loaded \" << pipe->manifest().name << \" v\" << "
         "pipe->manifest().version << \"\\n\";\n"
         "    if (!pipe->start(&err)) {\n"
         "        std::cerr << \"Start failed: \" << err << \"\\n\";\n"
         "        return 1;\n"
         "    }\n"
         "    if (!pipe->waitForEos(10000, &err)) {\n"
         "        std::cerr << \"Wait EOS: \" << err << \"\\n\";\n"
         "    }\n"
         "    pipe->stop();\n"
         "    return 0;\n"
         "}\n";
}

std::string GuideText(const Manifest& m, const doc::Shareable& shown) {
  const std::string lib = "lib" + m.name + ".so";
  std::string doc = "# " + m.name +
                    " — Compiled Pipeline Integration Guide\n\n"
                    "- **Shared Library:** `" +
                    lib +
                    "`\n"
                    "- **Version:** `" +
                    m.version +
                    "`\n"
                    "- **Description:** " +
                    m.description + "\n";

  doc += "\n## Exposed Parameters\n\n";
  if (m.params.empty()) {
    doc += "_None_\n";
  } else {
    doc += Row({"Name", "Target Element", "Property", "Type", "Default"}) +
           Row({"---", "---", "---", "---", "---"});
  }
  std::string cut;  // the parameters whose default is not shown whole
  const Manifest visible = VisibleManifest(m, shown);
  for (size_t i = 0; i < visible.params.size(); ++i) {
    const Param& p = visible.params[i];
    if (p.default_value != m.params[i].default_value) {
      cut += (cut.empty() ? "" : ", ") + Code(p.name);
    }
    doc += Row({Code(p.name), Code(p.element), Code(p.property), NameOf(p.type),
                Code(p.default_value)});
  }
  if (!cut.empty()) {
    doc += "\nThe default is shown without what is private in it: " + cut +
           ". Give your own with `setParam` before `start`.\n";
  }

  doc += "\n## Boundary Ports\n\n";
  if (m.ports.empty()) {
    doc += "_None (self-contained pipeline)_\n";
  } else {
    doc += Row({"Port Name", "Direction", "Element.Pad", "Caps"}) +
           Row({"---", "---", "---", "---"});
  }
  for (const Port& p : m.ports) {
    doc += Row({Code(p.name), p.is_src ? "`src (output)`" : "`sink (input)`",
                Code(p.element + "." + p.pad), Code(p.caps)});
  }

  doc +=
      "\n## C++ Host Usage (`gps::runtime::Pipeline`)\n\n```cpp\n"
      "auto pipe = gps::runtime::Pipeline::open(\"./" +
      lib + "\", &err);\n";
  for (const Param& p : m.params) {
    doc += "// pipe->setParam(\"" + p.name + "\", \"<value>\", &err);\n";
  }
  doc +=
      "pipe->start(&err);\npipe->waitForEos(10000, "
      "&err);\npipe->stop();\n```\n\n"
      "Build `example_host.cpp`:\n```sh\n"
      "g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl "
      "-lpthread -o example_host\n"
      "./example_host ./" +
      lib + "\n```\n\n";

  doc +=
      "## Native GStreamer Plugin Usage\n\n```sh\n"
      "GST_PLUGIN_PATH=. gst-inspect-1.0 " +
      m.name +
      "\n"
      "GST_PLUGIN_PATH=. gst-launch-1.0 " +
      m.name + "\n```\n\n";

  doc +=
      "## Host UI Team Integration Prompt\n\n```text\n"
      "Integrate the compiled GStreamer/DeepStream pipeline `" +
      lib +
      "` into our host application using "
      "`include/gps_runtime/pipeline.hpp` (class `gps::runtime::Pipeline`).\n"
      "1. Load `./" +
      lib + "` via `gps::runtime::Pipeline::open(...)`.\n";
  if (m.params.empty()) {
    doc +=
        "2. No exposed parameters are required; call `start()`, `pause()`, "
        "`stop()`, and `metrics()`.\n";
  } else {
    doc +=
        "2. Bind UI controls to these exposed parameters via `setParam(name, "
        "value)` / `getParam(name)`:\n";
  }
  for (const Param& p : m.params) {
    doc += "   - " + p.name + " (" + p.element + "." + p.property + ")\n";
  }
  if (!m.ports.empty()) doc += "3. Wire boundary I/O ports:\n";
  for (const Port& p : m.ports) {
    doc += "   - " + p.name +
           (p.is_src ? " (setFrameCallback): " : " (pushFrame): ") + p.caps +
           "\n";
  }
  doc += "```\n\n";

  doc +=
      "## Threads\n\n"
      "- Every function may be called from any thread; `waitForEos` blocks "
      "only its own.\n"
      "- Frame callbacks run on a GStreamer thread, the log callback on the "
      "module's own. They should return soon.\n"
      "- **Do not call `stop()` or destroy the pipeline inside a callback:** "
      "it waits for that very thread. `setParam` is fine.\n"
      "- A frame's `data` is valid during the callback only; copy what you "
      "keep.\n"
      "- After its end (EOS or an error) a pipeline must be stopped before it "
      "is started again. Parameters and callbacks stay.\n"
      "- `pushFrame` does not block: frames given faster than the pipeline "
      "takes them wait in memory.\n";
  return doc;
}

}  // namespace gps::ship
