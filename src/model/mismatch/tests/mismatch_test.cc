// mismatch_test.cc – what keeps two formats apart, and what is put between.
// SPDX-License-Identifier: MIT
#include "model/mismatch/mismatch.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "model/caps/caps.h"
#include "testing/check.h"

namespace {

using gps::model::CapsField;
using gps::model::CapsStructure;
using gps::model::Mismatch;
using gps::model::MismatchOf;
using gps::model::Sentence;

CapsField Is(const std::string& name, const std::string& value) {
  return {name, "", "fixed", {value}};
}
CapsField OneOf(const std::string& name, std::vector<std::string> values) {
  return {name, "", "list", std::move(values)};
}
CapsField From(const std::string& name, const std::string& min,
               const std::string& max) {
  return {name, "", "range", {min, max}};
}

CapsStructure Video(std::vector<CapsField> fields,
                    std::vector<std::string> features = {}) {
  return {"video/x-raw", std::move(features), std::move(fields)};
}

// "I420 | RGB | videoconvert"
std::string Told(const std::vector<CapsStructure>& given,
                 const std::vector<CapsStructure>& asked) {
  const Mismatch m = MismatchOf(given, asked);
  std::string out = m.given + " | " + m.asked + " |";
  for (const std::string& b : m.between) out += " " + b;
  return out;
}

void Same(const std::string& told, const std::string& want) {
  if (told != want) std::printf("   told: %s\n", told.c_str());
  GPS_CHECK(told == want);
}

}  // namespace

int main() {
  std::puts("-- pictures");
  Same(Told({Video({Is("format", "I420")})}, {Video({Is("format", "RGB")})}),
       "I420 | RGB | videoconvert");
  Same(Told({Video({Is("format", "I420")})},
            {Video({OneOf("format", {"RGB", "BGR", "RGBA", "BGRA"})})}),
       "I420 | RGB, BGR or 2 others | videoconvert");
  Same(Told({Video({Is("width", "640"), Is("height", "360")})},
            {Video({Is("width", "320"), Is("height", "240")})}),
       "640×360 | 320×240 | videoscale");
  Same(Told({Video({Is("format", "YUY2"), Is("width", "640"),
                    Is("height", "480"), Is("framerate", "30/1")})},
            {Video({Is("format", "NV12"), Is("width", "640"),
                    Is("height", "480"), Is("framerate", "60/1")})}),
       "YUY2, 30 fps | NV12, 60 fps | videoconvert videorate");
  Same(Told({Video({From("width", "1", "4096")})},
            {Video({Is("width", "8000")})}),
       "a width of 1 to 4096 | a width of 8000 | videoscale");
  Same(Told({Video({Is("format", "NV12")}, {"memory:NVMM"})},
            {Video({Is("format", "NV12")})}),
       "data in NVIDIA's memory | data in the computer's own memory | "
       "nvvideoconvert nvvidconv");
  Same(Told({Video({Is("format", "NV12")}, {"memory:NVMM"})},
            {Video({Is("format", "RGBA")}, {"memory:NVMM"})}),
       "NV12 | RGBA | nvvideoconvert");

  std::puts("-- sound");
  const auto sound = [](std::vector<CapsField> fields) {
    return CapsStructure{"audio/x-raw", {}, std::move(fields)};
  };
  Same(Told({sound({Is("rate", "44100"), Is("channels", "2")})},
            {sound({Is("rate", "48000"), Is("channels", "2")})}),
       "44.1 kHz | 48 kHz | audioresample");
  Same(Told({sound({Is("channels", "2")})}, {sound({Is("channels", "1")})}),
       "2 channels | 1 channel | audioconvert");

  std::puts("-- other kinds");
  Same(Told({Video({})}, {{"video/x-h264", {}, {}}}),
       "raw video | H.264 | x264enc openh264enc");
  Same(Told({{"video/x-h264", {}, {}}}, {Video({})}),
       "H.264 | raw video | avdec_h264 openh264dec");
  Same(Told({{"application/x-rtp", {}, {}}}, {{"video/x-h265", {}, {}}}),
       "RTP | H.265 | rtph265depay");
  Same(Told({sound({})}, {Video({})}), "raw audio | raw video |");
  Same(Told({{"video/x-h264", {}, {Is("stream-format", "avc")}}},
            {{"video/x-h264", {}, {Is("stream-format", "byte-stream")}}}),
       "stream-format avc | stream-format byte-stream | h264parse");

  std::puts("-- the closest of several, and none");
  Same(Told({Video({Is("format", "I420")})},
            {{"audio/x-raw", {}, {}}, Video({Is("format", "RGB")})}),
       "I420 | RGB | videoconvert");
  Same(Told({Video({Is("format", "I420")})},
            {Video({OneOf("format", {"I420", "RGB"})})}),
       " |  |");
  Same(Told({}, {Video({})}), " |  |");

  std::puts("-- as a sentence");
  const Mismatch m{"I420", "RGB", {"videoconvert"}};
  Same(Sentence(m, "scale", "show"),
       "scale gives I420, but show takes only RGB. Put videoconvert between "
       "them.");
  Same(
      Sentence(m, "scale", ""),
      "scale gives I420, but the link behind it asks for RGB. Put videoconvert "
      "behind scale.");
  Same(Sentence(m, "scale", "show", true),
       "scale gives I420, as the link behind it asks, but show takes only RGB. "
       "Put videoconvert in front of show.");
  Same(Sentence({}, "scale", "show"), "show refused what scale gives.");
  return gps::testing::Finish("mismatch_test");
}
