// sink.cc – an element that takes buffers out of the pipeline; see
// archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/codegen/literal.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

const ArchetypeCode kSink{
    "SinkElement",
    [](const Spec& spec) -> std::string {
      return "    void configure() { clockSync().setEnabled(" +
             std::string(Boolean(spec.clock_sync)) + "); }\n";
    },
    [](const Spec&) -> std::string { return ""; },
    "    GstFlowReturn consume(Buffer& buffer) override {\n",
    [](const Spec&) -> std::string {
      return "        (void)buffer;  // Take the buffer out here.\n"
             "        return GST_FLOW_OK;\n";
    },
};

}  // namespace gps::forge::codegen
