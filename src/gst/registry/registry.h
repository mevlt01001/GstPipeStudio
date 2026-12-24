// registry.h – what the GStreamer registry of this process knows about element
// factories; no GStreamer header.
// Secret: the registry questions: listing, looking again, a factory's role
// (source, sink, filter), pad templates and their pad properties, properties,
// which factories accept caps, loading a plugin file, the version and counts,
// which elements are not here.
// No element is known by name. gst_init must have been called.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_REGISTRY_REGISTRY_H_
#define GPS_GST_REGISTRY_REGISTRY_H_

#include <string>
#include <variant>
#include <vector>

#include "model/catalog/catalog.h"
#include "os/packages/packages.h"

namespace gps::gst {

std::vector<model::FactoryEntry> Factories();  // sorted by name
// Those of the factories that this registry does not have, each once.
std::vector<os::Absent> NotInstalled(const std::vector<std::string>& factories);
// The string says why not (unknown factory, a plugin whose libraries are
// missing).
std::variant<model::FactoryInfo, std::string> Factory(const std::string& name);
// Factories with a sink template that meets the caps, best rank first, then by
// name; "" = every one with a sink template.
std::variant<std::vector<std::string>, std::string> Compatible(
    const std::string& caps_text);
// Loads a plugin file into this process's registry: what it registers stays
// there (isolation is engine.supervisor's).
std::variant<std::vector<model::FactoryEntry>, std::string> PluginFile(
    const std::string& path);
// Looks at the plugin folders again: new and changed files are known from now
// on. A plugin this process has already loaded stays as it was loaded.
void Refresh();
model::VersionInfo Version();

}  // namespace gps::gst

#endif  // GPS_GST_REGISTRY_REGISTRY_H_
