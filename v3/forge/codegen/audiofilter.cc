// audiofilter.cc – an element that changes audio frames in place; see
// archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

const ArchetypeCode kAudioFilter{
    "AudioFilterElement",
    [](const Spec&) -> std::string { return "    void configure() {}\n"; },
    R"cpp(
    GstFlowReturn filterInPlace(AudioFrame& frame) override {
        (void)frame;  // Add per-frame processing here.
        return GST_FLOW_OK;
    }

    bool onAudioConfigured(const AudioInfo&, const AudioInfo&) override { return isInPlace(); }
)cpp",
};

}  // namespace gps::forge::codegen
