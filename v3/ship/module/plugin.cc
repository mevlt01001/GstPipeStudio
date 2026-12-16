// plugin.cc – the GStreamer face of a packaged pipeline: an element with the
// package's name.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/bin_host.h"
#include "ship/manifest/manifest.h"
#include "ship/module/module.h"
#include "ship/module/self.h"

namespace gps::ship {
namespace {

const Self* g_self = nullptr;  // set before GStreamer calls load

void load(gst::PluginLoad& plugin) {
  const Manifest& m = g_self->manifest;
  gst::BinDefinition bin{
      m.name, "GpsBin_" + m.name, m.name, m.description, g_self->plan,
      {},     ShowBundledPlugins};
  for (const Port& p : m.ports) bin.pads.push_back({p.name, p.is_src, p.caps});
  if (auto why = plugin.define(bin)) plugin.warn(*why);
}

}  // namespace

const void* PluginFace(const char* manifest, const char* plan) {
  g_self = self(manifest, plan);
  if (!g_self) return nullptr;
  const Manifest& m = g_self->manifest;
  return gst::PluginDescription(m.name.c_str(), m.description.c_str(),
                                m.version.c_str(), load);
}

}  // namespace gps::ship
