// factoryfilter_test.cc – a typed text and three choices narrow the catalog.
// SPDX-License-Identifier: MIT
#include "model/factoryfilter/factoryfilter.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"
#include "testing/check.h"

using gps::model::DomainChoice;
using gps::model::FactoryEntry;
using gps::model::FactoryFilter;
using gps::model::PadsChoice;
using gps::model::RoleChoice;

namespace {

FactoryEntry Of(std::string name, std::string klass) {
  FactoryEntry f;
  f.factory = std::move(name);
  f.klass = std::move(klass);
  f.long_name = f.factory + " element";
  return f;
}

std::vector<std::string> Names(const FactoryFilter& filter,
                               const std::vector<FactoryEntry>& all) {
  std::vector<std::string> out;
  for (const FactoryEntry& f : gps::model::Filtered(filter, all)) {
    out.push_back(f.factory);
  }
  return out;
}

}  // namespace

int main() {
  FactoryEntry src = Of("videotestsrc", "Source/Video");
  src.is_source = true;
  src.has_always_src = true;
  FactoryEntry sink = Of("autoaudiosink", "Sink/Audio");
  sink.is_sink = true;
  FactoryEntry demux = Of("qtdemux", "Codec/Demuxer");
  demux.has_always_sink = true;
  demux.has_sometimes_src = true;
  FactoryEntry mux = Of("nvstreammux", "Generic");
  mux.has_request_sink = true;
  mux.nvidia = true;
  FactoryEntry udp = Of("udpsrc", "Source/Network");
  udp.is_source = true;
  const std::vector<FactoryEntry> all{src, sink, demux, mux, udp};

  std::puts("-- nothing chosen: all");
  GPS_CHECK_EQ(Names({}, all).size(), 5U);
  GPS_CHECK(!FactoryFilter{}.Any());

  std::puts("-- role");
  FactoryFilter f;
  f.role = RoleChoice::kSource;
  GPS_CHECK(
      (Names(f, all) == std::vector<std::string>{"videotestsrc", "udpsrc"}));
  f.role = RoleChoice::kFilter;
  GPS_CHECK(
      (Names(f, all) == std::vector<std::string>{"qtdemux", "nvstreammux"}));
  f.role = RoleChoice::kSink;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"autoaudiosink"}));

  std::puts("-- pads");
  f = {};
  f.pads = PadsChoice::kSometimes;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"qtdemux"}));
  f.pads = PadsChoice::kRequest;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"nvstreammux"}));

  std::puts("-- domain: the class's words; DeepStream: NVIDIA's");
  f = {};
  f.domain = DomainChoice::kVideo;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"videotestsrc"}));
  f.domain = DomainChoice::kNetwork;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"udpsrc"}));
  f.domain = DomainChoice::kDeepStream;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"nvstreammux"}));

  std::puts("-- text: every word, anywhere, any case");
  f = {};
  f.text = "SRC video";
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"videotestsrc"}));
  f.text = "source";  // the class
  f.role = RoleChoice::kSource;
  f.domain = DomainChoice::kNetwork;
  GPS_CHECK((Names(f, all) == std::vector<std::string>{"udpsrc"}));
  GPS_CHECK(f.Any());

  std::puts("-- text: what one wants, everyday ones first and in their order");
  const std::vector<FactoryEntry> cameras{
      Of("camerabin", "Generic/Bin/Camera"), Of("filesink", "Sink/File"),
      Of("rtspsrc", "Source/Network"), Of("v4l2src", "Source/Video")};
  f = {};
  f.text = "camera";
  GPS_CHECK((Names(f, cameras) ==
             std::vector<std::string>{"v4l2src", "rtspsrc", "camerabin"}));
  f.text = "save";
  GPS_CHECK((Names(f, cameras) == std::vector<std::string>{"filesink"}));

  std::puts("-- the words a command line uses");
  GPS_CHECK(gps::model::RoleNamed("Sink") == RoleChoice::kSink);
  GPS_CHECK(gps::model::PadsNamed("request") == PadsChoice::kRequest);
  GPS_CHECK(gps::model::DomainNamed("deepstream") == DomainChoice::kDeepStream);
  GPS_CHECK(!gps::model::DomainNamed("radio").has_value());
  GPS_CHECK(gps::model::RoleChoices().front().value == RoleChoice::kAny);
  return gps::testing::Finish("factoryfilter_test");
}
