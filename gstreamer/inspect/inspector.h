// inspector.h – what the GStreamer registry knows about elements, as the plain structs of catalog.h (SPEC 7, gps-inspect).
// Everything here comes from the registry, pad templates and GParamSpec. No element is known by name.
#pragma once

#include <string>
#include <vector>

#include <gst/gst.h>

#include "catalog.h"

namespace gps {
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

}  // namespace engine

class GstFactoryInspector final : public engine::IFactoryInspector {
public:
    std::vector<FactoryEntry> listFactories() const override;
    bool inspectPluginFile(const std::string& path, std::vector<FactoryEntry>* out, std::string* error) const override;
    bool inspect(const std::string& factory, ElementInfo* out, std::string* error) const override;
    bool compatibleFactories(const std::string& capsText, std::vector<std::string>* out, std::string* error) const override;
    bool parseCaps(const std::string& text, std::string* normalized, std::vector<StructureInfo>* out, std::string* error) const override;
};

// ---- the questions
std::vector<FactoryEntry> listFactories();
bool inspectPluginFile(const std::string& path, std::vector<FactoryEntry>* out, std::string* error);
bool inspect(const std::string& factory, ElementInfo* out, std::string* error);
// Factories with a sink pad template that intersects the caps, best rank first, then by name.
// Empty caps text: every factory that has a sink template.
bool compatibleFactories(const std::string& capsText, std::vector<std::string>* out, std::string* error);
bool parseCaps(const std::string& text, std::string* normalized, std::vector<StructureInfo>* out, std::string* error);

// gps-inspect version: GStreamer numbers from gst_version(), the nvidia flag count and the registry counts.
VersionInfo versionInfo(const std::vector<FactoryEntry>& entries);

}  // namespace gps
