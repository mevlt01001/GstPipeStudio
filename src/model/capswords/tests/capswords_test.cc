// capswords_test.cc – what caps say at a glance, and in full.
// SPDX-License-Identifier: MIT
#include "model/capswords/capswords.h"

#include <cstdio>
#include <string>

#include "testing/check.h"

namespace {

std::string Brief(const std::string& caps) {
  std::string out;
  for (const std::string& line : gps::model::WordsOf(caps).brief) {
    out += (out.empty() ? "" : " | ") + line;
  }
  return out;
}

std::string All(const std::string& caps) {
  std::string out;
  for (const auto& [what, value] : gps::model::WordsOf(caps).all) {
    out += what + "=" + value + ";";
  }
  return out;
}

}  // namespace

int main() {
  std::puts("-- at a glance");
  const std::string gpu =
      "video/x-raw(memory:NVMM), width=(int)1280, height=(int)720, "
      "framerate=(fraction)30/1, format=(string)NV12, batch-size=(int)2";
  GPS_CHECK_EQ(Brief(gpu),
               std::string("1280×720 | NV12 | 30 fps | NVMM memory"));
  GPS_CHECK_EQ(Brief("video/x-raw, format=(string)I420, width=(int)320, "
                     "height=(int)240, framerate=(fraction)30000/1001"),
               std::string("320×240 | I420 | 29.97 fps"));
  GPS_CHECK_EQ(Brief("video/x-raw, format=(string)I420, "
                     "framerate=(fraction)0/1"),
               std::string("I420"));
  GPS_CHECK_EQ(Brief("audio/x-raw, format=(string)S16LE, rate=(int)44100, "
                     "channels=(int)2"),
               std::string("S16LE | 44.1 kHz · 2 ch"));
  GPS_CHECK_EQ(Brief("video/x-h264, stream-format=(string)byte-stream, "
                     "width=(int)640, height=(int)480"),
               std::string("H.264 | 640×480"));
  GPS_CHECK_EQ(Brief("application/x-own"), std::string("application/x-own"));
  GPS_CHECK_EQ(Brief("video/x-raw, width=640"), std::string("640 wide"));
  GPS_CHECK_EQ(Brief("video/x-raw, height=480"), std::string("480 high"));
  GPS_CHECK_EQ(Brief(""), std::string());

  std::puts("-- in full; commas inside a value are its own");
  GPS_CHECK_EQ(All(gpu), std::string("What=Raw video;Size=1280×720;"
                                     "Format=NV12;Frame rate=30 fps;"
                                     "Memory=NVMM;batch-size=2;"));
  GPS_CHECK_EQ(All("a/b, list=(int){ 1, 2 }, text=(string)\"x, \\\"y\\\"\", "
                   "flag=(boolean)true; c/d, no=1"),
               std::string("What=a/b;list={ 1, 2 };text=x, \\\"y\\\";"
                           "flag=true;"));
  GPS_CHECK(All("broken, (=,\"x").starts_with("What=broken;"));  // no crash
  return gps::testing::Finish("capswords_test");
}
