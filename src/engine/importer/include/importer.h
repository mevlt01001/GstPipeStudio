// importer.h – a gst-launch description read into a Graph: parsed by GStreamer, then its elements, properties and linked pads (gps-import).
#pragma once

#include "iengine_capabilities.h"
#include <string>

namespace gps {

class GstPipelineImporter final : public engine::IPipelineImporter {
public:
    bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error) const override;
};

// Parse a gst-launch pipeline in this process, then inspect its native elements,
// properties and linked pads. A short optional probe lets dynamic pads appear.
// It cannot attach to a GstPipeline owned by another process.
bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error);

} // namespace gps
