// self.h – ship.module's own part: the package this shared library is.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_SHIP_MODULE_SELF_H_
#define GPS_V3_SHIP_MODULE_SELF_H_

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
void ShowBundledPlugins();

}  // namespace gps::ship

#endif  // GPS_V3_SHIP_MODULE_SELF_H_
