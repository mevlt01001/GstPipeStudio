// verdict_test.cc – what ends a run, and as what.
// SPDX-License-Identifier: MIT
#include "engine/verdict/verdict.h"

#include <optional>
#include <string>

#include "engine/api/api.h"
#include "gst/pipeline/pipeline.h"
#include "model/padkey/padkey.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace gst = gps::gst;
namespace model = gps::model;
using End = engine::RunResult::End;
using Kind = gst::BusEvent::Kind;
using gps::testing::Contains;

namespace {

const model::SrcPadKey kMissing{"dm", "audio_%u", 0}, kFree{"v", "src", -1};

void Check(const std::optional<engine::RunResult>& got, End end,
           const std::string& text, const std::string& element) {
  GPS_CHECK(got);
  if (!got) return;
  GPS_CHECK(got->end == end);
  GPS_CHECK(Contains(got->message, text));
  GPS_CHECK_EQ(got->element, element);
}

}  // namespace

int main() {
  gst::Snapshot s;
  GPS_CHECK(!engine::ProblemOf(s, true));

  s.free_src_pads = {kFree};
  Check(engine::ProblemOf(s, false), End::kRefused,
        "v.src has no link. Link it", "v");
  Check(engine::ProblemOf(s, true), End::kRefused,
        "came while it ran and has no link: v.src", "v");
  s.refused_links = {{{"other", "src", -1}, {"k", "sink"}, "not this one"},
                     {kFree, {"k", "sink"}, "caps do not match"}};
  Check(engine::ProblemOf(s, false), End::kRefused,
        "link v.src -> k.sink was refused: caps do not match", "v");
  s.refused_links[1].further_on = {{"b", "src", -1}, "b gives A", {}, false};
  Check(engine::ProblemOf(s, false), End::kRefused, "b gives A", "b");

  s.missing_pads = {kMissing};  // the cause of what follows it
  Check(engine::ProblemOf(s, true), End::kError, "dm.audio_0 never came", "dm");
  s.failure = gst::BuildError{"m", "boom"};
  Check(engine::ProblemOf(s, true), End::kError, "boom", "m");

  const gst::BusEvent error{Kind::kError, "k", "words", "k: words"};
  Check(engine::EndOf(error, {}), End::kError, "k: words", "k");
  Check(engine::EndOf(error, s), End::kError, "dm.audio_0 never came", "dm");
  Check(engine::EndOf({Kind::kEos, "", "", ""}, {}), End::kEos, "", "");
  for (Kind k : {Kind::kWarning, Kind::kAsyncDone, Kind::kUnknownData}) {
    GPS_CHECK(!engine::EndOf({k, "e", "t", "m"}, s));
  }
  return gps::testing::Finish("verdict_test");
}
