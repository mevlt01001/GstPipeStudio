// environment.h – what the studio needs from a computer, and what of it is not
// there.
// Secret: what is asked (GStreamer's start and its version), the oldest
// GStreamer the studio runs on, and what most people need besides: one element
// stands for each of Ubuntu's usual packages.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_ENVIRONMENT_ENVIRONMENT_H_
#define GPS_DOC_ENVIRONMENT_ENVIRONMENT_H_

#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"
#include "os/packages/packages.h"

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

// Something that is not here and that most people need sooner or later.
struct Lack {
  std::string purpose;  // what it is for: "the H.264 encoder"
  os::Absent part;      // no element when it is the tools that build
};

// installed: the elements that are here; can_build: whether elements of one's
// own can be built.
std::vector<Lack> Lacking(const std::vector<model::FactoryEntry>& installed,
                          bool can_build);
// One command for all of them, or "".
std::string InstallCommand(const std::vector<Lack>& lacking);

}  // namespace gps::doc

#endif  // GPS_DOC_ENVIRONMENT_ENVIRONMENT_H_
