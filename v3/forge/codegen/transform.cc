// transform.cc – an element that turns one buffer into another; see
// archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

const ArchetypeCode kTransform{
    "TransformElement",
    [](const Spec&) -> std::string { return "    void configure() {}\n"; },
    R"cpp(
    GstFlowReturn transform(Buffer& buffer, SrcPort& src) override {
        return src.push(std::move(buffer));
    }
)cpp",
};

}  // namespace gps::forge::codegen
