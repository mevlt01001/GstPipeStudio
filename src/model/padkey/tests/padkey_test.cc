// padkey_test.cc – the pad naming scheme.
// SPDX-License-Identifier: MIT
#include "model/padkey/padkey.h"

#include <utility>

#include "testing/check.h"

using gps::model::DisplayName;
using gps::model::ExpandSlot;
using gps::model::PadPresence;
using gps::model::PadText;
using gps::model::SinkKeyOf;
using gps::model::SinkPadKey;
using gps::model::SpokenName;
using gps::model::SrcFromText;
using gps::model::SrcKeyOf;
using gps::model::SrcPadKey;

int main() {
  // An Always pad is its name; a numbered pad is template + arrival order.
  GPS_CHECK_EQ(PadText(*SrcFromText("v", "src")), std::string("src"));
  GPS_CHECK(*SrcFromText("v", "src") == (SrcPadKey{"v", "src", -1}));
  GPS_CHECK(*SrcFromText("t", "src_%u#3") == (SrcPadKey{"t", "src_%u", 3}));
  GPS_CHECK_EQ(PadText(SrcPadKey{"t", "src_%u", 3}), std::string("src_%u#3"));
  GPS_CHECK(!SrcFromText("v", ""));

  // Not a number after '#', or '#' first: the whole text is a pad name.
  GPS_CHECK(*SrcFromText("v", "a#b") == (SrcPadKey{"v", "a#b", -1}));
  GPS_CHECK(*SrcFromText("v", "#1") == (SrcPadKey{"v", "#1", -1}));
  GPS_CHECK(*SrcFromText("v", "x#123456789") ==
            (SrcPadKey{"v", "x#123456789", -1}));

  // The key of an arriving pad.
  GPS_CHECK(SrcKeyOf("d", "video_0", "video_%u", false, 0) ==
            (SrcPadKey{"d", "video_%u", 0}));
  GPS_CHECK(SrcKeyOf("v", "src", "src", true, 7) ==
            (SrcPadKey{"v", "src", -1}));

  // A sink pad: a Request one by its template, any other by its name.
  GPS_CHECK(SinkKeyOf("mix", "sink_3", "sink_%u", PadPresence::kRequest) ==
            (SinkPadKey{"mix", "sink_%u"}));
  GPS_CHECK(SinkKeyOf("d", "sink_3", "sink_%u", PadPresence::kSometimes) ==
            (SinkPadKey{"d", "sink_3"}));

  // Display names.
  GPS_CHECK_EQ(DisplayName(SrcPadKey{"dm", "audio_%u", 0}),
               std::string("dm.audio_%u#0"));
  GPS_CHECK_EQ(SpokenName(SrcPadKey{"dm", "audio_%u", 0}), "dm.audio_0");
  GPS_CHECK_EQ(SpokenName(SrcPadKey{"dm", "p_%s", 1}), "dm.p_%s#1");
  GPS_CHECK_EQ(SpokenName(SrcPadKey{"v", "src", -1}), "v.src");
  GPS_CHECK_EQ(DisplayName(SinkPadKey{"mix", "sink_%u"}),
               std::string("mix.sink_%u"));

  // A sink Request template takes many links; a name without a slot (flvmux
  // "audio") counts as one pad.
  GPS_CHECK((SinkPadKey{"mix", "sink_%u"}.IsRequestTemplate()));
  GPS_CHECK(!(SinkPadKey{"mux", "audio"}.IsRequestTemplate()));

  GPS_CHECK_EQ(gps::model::OpenName("conv", "src_0"),
               std::string("conv_src_0"));

  // Template slots.
  GPS_CHECK_EQ(ExpandSlot("sink_%u", 3), std::string("sink_3"));
  GPS_CHECK_EQ(ExpandSlot("src_%d", 0), std::string("src_0"));
  GPS_CHECK_EQ(ExpandSlot("sink", 1), std::string(""));
  gps::model::SinkNames names;
  GPS_CHECK_EQ(names.Next({"mix", "sink_%u"}), std::string("sink_0"));
  GPS_CHECK_EQ(names.Next({"mix", "sink_%u"}), std::string("sink_1"));
  GPS_CHECK_EQ(names.Next({"other", "sink_%u"}), std::string("sink_0"));
  GPS_CHECK_EQ(names.Next({"mux", "audio"}), std::string("audio"));
  using gps::model::FitsTemplate;
  GPS_CHECK(FitsTemplate("sink_3", "sink_%u") &&
            FitsTemplate("src_12", "src_%d") &&
            FitsTemplate("src_a1", "src_%s"));
  GPS_CHECK(FitsTemplate("recv_rtp_src_0_77_96", "recv_rtp_src_%u_%u_%u") &&
            FitsTemplate("sink", "sink"));
  GPS_CHECK(FitsTemplate("src_1a6f0ea4", "src_%08x") &&
            FitsTemplate("video_0_00041", "video_%01x_%05x") &&
            !FitsTemplate("src_1a6g", "src_%08x"));
  for (const char* other :
       {"sink_", "sink_x", "sink_3x", "src_3", "sink", "xsink_3"}) {
    GPS_CHECK(!FitsTemplate(other, "sink_%u"));
  }
  GPS_CHECK((gps::model::SplitMember("q.src_%u") ==
             std::make_pair(std::string("q"), std::string("src_%u"))));
  GPS_CHECK((gps::model::SplitMember("dec.caps.width") ==
             std::make_pair(std::string("dec"), std::string("caps.width"))));
  GPS_CHECK(!gps::model::SplitMember("src") &&
            !gps::model::SplitMember(".src") && !gps::model::SplitMember("q."));
  return gps::testing::Finish("padkey_test");
}
