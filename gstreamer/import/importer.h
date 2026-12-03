// importer.h – a gst-launch description read into a Graph: parsed by GStreamer, then its elements, properties and linked pads (gps-import).
#pragma once

#include <string>
#include <vector>

#include "graph.h"

namespace gps {

struct ImportResult {
    Graph graph;
    std::string nativeName;
    std::vector<std::string> warnings;
};

namespace engine {

// Pure Lakos Protocol Class for importing a pipeline launch description into an authored Graph.
class IPipelineImporter {
public:
    virtual ~IPipelineImporter() = default;
    virtual bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error) const = 0;
};

}  // namespace engine

class GstPipelineImporter final : public engine::IPipelineImporter {
public:
    bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error) const override;
};

// Parse a gst-launch pipeline in this process, then inspect its native elements,
// properties and linked pads. A short optional probe lets dynamic pads appear.
// It cannot attach to a GstPipeline owned by another process.
bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error);

} // namespace gps
