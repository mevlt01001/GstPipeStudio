#pragma once

#include "catalog.h"
#include "graph.h"

#include <string>
#include <vector>

namespace gps {

struct ImportResult {
    Graph graph;
    std::string nativeName;
    std::vector<std::string> warnings;
};

namespace engine {

// Pure Lakos Protocol Class for querying element factories and caps from the media engine.
class IFactoryInspector {
public:
    virtual ~IFactoryInspector() = default;
    virtual std::vector<FactoryEntry> listFactories() const = 0;
    virtual bool inspectPluginFile(const std::string& path, std::vector<FactoryEntry>* out, std::string* error) const = 0;
    virtual bool inspect(const std::string& factory, ElementInfo* out, std::string* error) const = 0;
    virtual bool compatibleFactories(const std::string& capsText, std::vector<std::string>* out, std::string* error) const = 0;
    virtual bool parseCaps(const std::string& text, std::string* normalized, std::vector<StructureInfo>* out, std::string* error) const = 0;
};

// Pure Lakos Protocol Class for importing a pipeline launch description into an authored Graph.
class IPipelineImporter {
public:
    virtual ~IPipelineImporter() = default;
    virtual bool importLaunch(const std::string& description, int probeMs, ImportResult* out, std::string* error) const = 0;
};

}  // namespace engine
}  // namespace gps
