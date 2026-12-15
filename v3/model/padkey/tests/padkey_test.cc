// padkey_test.cc – the pad naming scheme (v2 plan_test identities,
// pipeline_test padRefs).
// SPDX-License-Identifier: MIT
#include "model/padkey/padkey.h"

#include "testing/check.h"

using namespace gps::model;

int main() {
  // An Always pad is its name; a numbered pad is template + arrival order.
  CHECK_EQ(padText(*srcFromText("v", "src")), std::string("src"));
  CHECK(*srcFromText("v", "src") == (SrcPadKey{"v", "src", -1}));
  CHECK(*srcFromText("t", "src_%u#3") == (SrcPadKey{"t", "src_%u", 3}));
  CHECK_EQ(padText(SrcPadKey{"t", "src_%u", 3}), std::string("src_%u#3"));
  CHECK(!srcFromText("v", ""));

  // Not a number after '#', or '#' first: the whole text is a pad name.
  CHECK(*srcFromText("v", "a#b") == (SrcPadKey{"v", "a#b", -1}));
  CHECK(*srcFromText("v", "#1") == (SrcPadKey{"v", "#1", -1}));
  CHECK(*srcFromText("v", "x#123456789") ==
        (SrcPadKey{"v", "x#123456789", -1}));

  // The key of an arriving pad.
  CHECK(srcKeyOf("d", "video_0", "video_%u", false, 0) ==
        (SrcPadKey{"d", "video_%u", 0}));
  CHECK(srcKeyOf("v", "src", "src", true, 7) == (SrcPadKey{"v", "src", -1}));

  // A sink pad: a Request one by its template, any other by its name.
  CHECK(sinkKeyOf("mix", "sink_3", "sink_%u", PadPresence::Request) ==
        (SinkPadKey{"mix", "sink_%u"}));
  CHECK(sinkKeyOf("d", "sink_3", "sink_%u", PadPresence::Sometimes) ==
        (SinkPadKey{"d", "sink_3"}));

  // Display names.
  CHECK_EQ(displayName(SrcPadKey{"dm", "audio_%u", 0}),
           std::string("dm.audio_%u#0"));
  CHECK_EQ(displayName(SinkPadKey{"mix", "sink_%u"}),
           std::string("mix.sink_%u"));

  // A sink Request template takes many links; a name without a slot (flvmux
  // "audio") counts as one pad.
  CHECK((SinkPadKey{"mix", "sink_%u"}.isRequestTemplate()));
  CHECK(!(SinkPadKey{"mux", "audio"}.isRequestTemplate()));

  CHECK_EQ(gps::model::openName("conv", "src_0"), std::string("conv_src_0"));

  // Template slots.
  CHECK_EQ(expandSlot("sink_%u", 3), std::string("sink_3"));
  CHECK_EQ(expandSlot("src_%d", 0), std::string("src_0"));
  CHECK_EQ(expandSlot("sink", 1), std::string(""));
  using gps::model::fitsTemplate;
  CHECK(fitsTemplate("sink_3", "sink_%u") && fitsTemplate("src_12", "src_%d") &&
        fitsTemplate("src_a1", "src_%s"));
  CHECK(fitsTemplate("recv_rtp_src_0_77_96", "recv_rtp_src_%u_%u_%u") &&
        fitsTemplate("sink", "sink"));
  for (const char* other :
       {"sink_", "sink_x", "sink_3x", "src_3", "sink", "xsink_3"})
    CHECK(!fitsTemplate(other, "sink_%u"));
  CHECK((gps::model::splitMember("q.src_%u") ==
         std::make_pair(std::string("q"), std::string("src_%u"))));
  CHECK((gps::model::splitMember("dec.caps.width") ==
         std::make_pair(std::string("dec"), std::string("caps.width"))));
  CHECK(!gps::model::splitMember("src") && !gps::model::splitMember(".src") &&
        !gps::model::splitMember("q."));
  return gps::testing::finish("padkey_test");
}
