// sink.cc – an element that consumes buffers; see archetype.h.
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
             std::string(boolean(spec.clock_sync)) + "); }\n";
    },
    R"cpp(
    GstFlowReturn consume(Buffer& buffer) override {
        (void)buffer;  // Handle an incoming buffer here.
        return GST_FLOW_OK;
    }
)cpp",
};

}  // namespace gps::forge::codegen
