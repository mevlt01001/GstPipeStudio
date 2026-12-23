// trial.h – a custom element tried on a moving test picture.
// Secret (C66): the pipelines an element is tried and shown in (the test
// picture, what stands around the element so that its formats and size do not
// matter), how the pictures before and after it are kept, and when two
// pictures count as different.
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_FORGE_TRIAL_TRIAL_H_
#define GPS_V3_FORGE_TRIAL_TRIAL_H_

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "forge/spec/spec.h"
#include "forge/store/store.h"
#include "wire/wire.h"

namespace gps::forge {

inline constexpr int kTrialWidth = 320;
inline constexpr int kTrialHeight = 240;
inline constexpr int kTrialFps = 30;  // the frames, played over and over,
                                      // move without a jump

// gst-launch's words for the picture things are tried on: bars that move, so
// that a run is seen to run.
std::string TestPicture();

struct Trial {
  std::string why;  // "" when it was played to its end
  // RGBA, kTrialWidth × kTrialHeight, one after the other. before: none for a
  // source.
  std::vector<std::string> before, after;
  std::array<double, 3> mean_before{}, mean_after{};  // red, green, blue, 0–255
  bool pretended = false;  // it asks what detectors found: a pretend one said
  double changed_percent = 0;      // of the pixels, over all the frames
  std::vector<std::string> lines;  // what was said while it played
};

// Why an element of this kind has no picture to be tried on; nullopt: it has.
std::optional<std::string> WhyNoTrial(const Spec& spec);
// Plays it, with its properties at their defaults; an element whose sources are
// not what is installed is not played. Blocks, some seconds at most; stop:
// asked again and again.
Trial Try(engine::Runner& engine, const Entry& element,
          const std::function<bool()>& stop);
// In words: "93% of the picture changed. On average red went from 118 to 0 …".
std::string Summary(const Trial& trial);
// Into a folder: the middle frame before and after, as <id>-before.ppm and
// <id>-after.ppm. "": none is written.
wire::ElementTrial ReplyTo(const Trial& trial, const std::string& id,
                           const std::string& folder = "");

// The gst-launch line of a small pipeline that shows it on the screen: where
// using it begins; a pretend detector stands before one that works on what
// detectors find. "" when WhyNoTrial.
std::string ShowLaunch(const Entry& element);

}  // namespace gps::forge

#endif  // GPS_V3_FORGE_TRIAL_TRIAL_H_
