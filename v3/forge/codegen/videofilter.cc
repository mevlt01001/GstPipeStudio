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
    R"cpp(
    GstFlowReturn filterInPlace(VideoFrame& frame) override {
        (void)frame;  // Add per-frame processing here.
        return GST_FLOW_OK;
    }

    bool onVideoConfigured(const VideoInfo&, const VideoInfo&) override { return isInPlace(); }
)cpp",
};

}  // namespace gps::forge::codegen
