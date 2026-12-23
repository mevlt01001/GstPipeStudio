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
    [](const Spec&) -> std::string { return ""; },
    "    GstFlowReturn transform(Buffer& buffer, SrcPort& src) override {\n",
    [](const Spec&) -> std::string {
      return "        return src.push(std::move(buffer));  // as it came\n";
    },
};

}  // namespace gps::forge::codegen
