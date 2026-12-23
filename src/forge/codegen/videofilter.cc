// videofilter.cc – an element that changes video frames in place; see
// archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

const ArchetypeCode kVideoFilter{
    "VideoFilterElement",
    [](const Spec&) -> std::string { return "    void configure() {}\n"; },
    [](const Spec&) -> std::string {
      return "    bool onVideoConfigured(const VideoInfo&, const VideoInfo&) "
             "override { return isInPlace(); }\n";
    },
    "    GstFlowReturn filterInPlace(VideoFrame& frame) override {\n",
    [](const Spec&) -> std::string {
      return "        (void)frame;  // Change the frame's pixels here.\n"
             "        return GST_FLOW_OK;\n";
    },
};

}  // namespace gps::forge::codegen
