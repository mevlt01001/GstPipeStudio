// search_test.cc – what is found, and in which order.
// SPDX-License-Identifier: MIT
#include "search/search.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "testing/check.h"

using gps::search::Thing;
using gps::search::Typed;

namespace {

// The names of what fits, the best first, as a list shows them.
std::string Order(std::string_view typed, const std::vector<Thing>& things) {
  const Typed text(typed);
  std::vector<const Thing*> fit;
  for (const Thing& t : things) {
    if (text.Rank(t)) fit.push_back(&t);
  }
  std::ranges::stable_sort(fit, [&](const Thing* a, const Thing* b) {
    return *text.Rank(*a) < *text.Rank(*b);
  });
  std::string out;
  for (const Thing* t : fit) {
    out += (out.empty() ? "" : " ") + std::string(t->name);
  }
  return out;
}

}  // namespace

int main() {
  const std::vector<Thing> things{
      {"camerabin", "", "Camera Bin Generic/Bin/Camera"},
      {"cvtscale", "", "Scales"},
      {"filesink", "A file save write record", "File Sink", true},
      {"v4l2src", "A camera on this computer webcam usb", "Source/Video", true},
      {"videoscale", "Another size resize bigger smaller", "Video scaler",
       true},
      {"scaletempo", "", "Scaletempo Filter/Effect/Rate"},
      {"wavescope", "", "Saved waves"},
  };
  std::puts("-- plain words before a stranger's name; all words are needed");
  GPS_CHECK_EQ(Order("camera", things), "v4l2src camerabin");
  GPS_CHECK_EQ(Order("usb Camera", things), "v4l2src");
  GPS_CHECK_EQ(Order("save", things), "filesink wavescope");
  std::puts("-- the name: its beginning, a part of it, then the description");
  GPS_CHECK_EQ(Order("scale", things), "videoscale scaletempo cvtscale");
  GPS_CHECK_EQ(Order("scaletempo", things), "scaletempo");
  GPS_CHECK_EQ(Order("v4l2SRC", things), "v4l2src");
  GPS_CHECK_EQ(Order("nothing like it", things), "");
  std::puts("-- H.264 or h264, x-raw or xraw: the same");
  const std::vector<Thing> codecs{{"openh264enc", "", "OpenH264 encoder"},
                                  {"avdec_h264", "", "libav H.264 decoder"}};
  GPS_CHECK_EQ(Order("H.264", codecs), "openh264enc avdec_h264");
  GPS_CHECK_EQ(Order("avdec-h264", codecs), "avdec_h264");
  GPS_CHECK_EQ(Order("-- avdec", codecs), "");
  std::puts("-- nothing typed: all, as they were");
  GPS_CHECK(Order("  ", things).starts_with("camerabin cvtscale filesink"));
  GPS_CHECK(Typed(" ").empty());
  return gps::testing::Finish("search_test");
}
