// self.h – ship.module's own part: the package this shared library is.
#pragma once

#include "model/plan/plan.h"
#include "ship/manifest/manifest.h"

namespace gps::ship {

struct Self {
  Manifest manifest;
  model::Plan plan;
};

// Read once, kept for the life of the process; null when the texts are not a
// package's.
const Self* self(const char* manifest, const char* plan);

// The plugins folder beside this shared library, shown to GStreamer once;
// GStreamer must have been started.
void showBundledPlugins();

}  // namespace gps::ship
