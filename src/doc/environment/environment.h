// environment.h – whether the engine can be used, and why not.
// Secret (C36): what is asked (GStreamer's start and its version) and the
// oldest GStreamer the studio runs on; v2's words
// (studio/environment/startup/startupcheck).
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_ENVIRONMENT_ENVIRONMENT_H_
#define GPS_V3_DOC_ENVIRONMENT_ENVIRONMENT_H_

#include <string>
#include <string_view>

#include "model/catalog/catalog.h"

namespace gps::doc {

struct GstVersion {
  int major = 0;
  int minor = 0;
};
inline constexpr GstVersion kMinGst{1, 20};  // the one place to change it

struct Readiness {
  bool ready = false;
  std::string text;  // for the status bar, and why not for the Retry screen
};

// init_error: what gst::init said ("": it started); version: the engine's,
// asked only when it started.
Readiness Check(std::string_view init_error, const model::VersionInfo& version);

}  // namespace gps::doc

#endif  // GPS_V3_DOC_ENVIRONMENT_ENVIRONMENT_H_
