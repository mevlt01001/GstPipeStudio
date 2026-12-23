// audiofilter.cc – an element that changes audio samples in place; see
// archetype.h.
// SPDX-License-Identifier: MIT
#include <string>

#include "forge/codegen/archetype.h"
#include "forge/spec/spec.h"

namespace gps::forge::codegen {

const ArchetypeCode kAudioFilter{
    "AudioFilterElement",
    [](const Spec&) -> std::string { return "    void configure() {}\n"; },
    [](const Spec&) -> std::string {
      return "    bool onAudioConfigured(const AudioInfo&, const AudioInfo&) "
             "override { return isInPlace(); }\n";
    },
    "    GstFlowReturn filterInPlace(AudioFrame& frame) override {\n",
    [](const Spec&) -> std::string {
      return "        (void)frame;  // Change the samples here.\n"
             "        return GST_FLOW_OK;\n";
    },
};

}  // namespace gps::forge::codegen
