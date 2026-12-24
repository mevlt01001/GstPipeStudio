// kind_test.cc – kinds from the classes that GStreamer 1.20 and DeepStream 7.1
// give their elements.
// SPDX-License-Identifier: MIT
#include "model/kind/kind.h"

#include <string>

#include "model/catalog/catalog.h"
#include "testing/check.h"

using gps::model::FactoryEntry;
using gps::model::Kind;
using gps::model::KindOf;

namespace {

FactoryEntry Of(const std::string& name, const std::string& klass,
                bool nvidia = false) {
  FactoryEntry f;
  f.factory = name;
  f.klass = klass;
  f.nvidia = nvidia;
  return f;
}

}  // namespace

int main() {
  FactoryEntry uri = Of("uridecodebin", "Generic/Bin/Decoder");
  uri.is_source = true;
  GPS_CHECK(KindOf(uri) == Kind::kSource);
  FactoryEntry split = Of("splitmuxsink", "Generic/Bin/Muxer");
  split.is_sink = true;
  GPS_CHECK(KindOf(split) == Kind::kSink);
  GPS_CHECK(KindOf(Of("videoscale", "Filter/Converter/Video/Scaler")) ==
            Kind::kFilter);
  GPS_CHECK(KindOf(Of("decodebin", "Generic/Bin/Decoder")) == Kind::kCodec);
  GPS_CHECK(KindOf(Of("h264parse", "Codec/Parser/Converter/Video")) ==
            Kind::kCodec);
  GPS_CHECK(KindOf(Of("rtph264pay", "Codec/Payloader/Network/RTP")) ==
            Kind::kCodec);
  GPS_CHECK(KindOf(Of("queue", "Generic")) == Kind::kQueue);
  GPS_CHECK(KindOf(Of("tee", "Generic")) == Kind::kBranch);
  GPS_CHECK(KindOf(Of("mp4mux", "Codec/Muxer")) == Kind::kBranch);
  GPS_CHECK(KindOf(Of("volume", "Filter/Effect/Audio")) == Kind::kSound);
  GPS_CHECK(KindOf(Of("nvinfer", "NvInfer Plugin", true)) == Kind::kAi);
  GPS_CHECK(KindOf(Of("nvstreammux", "Generic", true)) == Kind::kBranch);
  GPS_CHECK(KindOf(Of("nvvideoconvert", "Filter/Converter/Video/Scaler",
                      true)) == Kind::kFilter);
  GPS_CHECK(KindOf(Of("identity", "Generic")) == Kind::kFilter);
  return gps::testing::Finish("kind_test");
}
