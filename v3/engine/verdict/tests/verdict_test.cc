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
using gps::testing::contains;

namespace {

const model::SrcPadKey kMissing{"dm", "audio_%u", 0}, kFree{"v", "src", -1};

void check(const std::optional<engine::RunResult>& got, End end,
           const std::string& text, const std::string& element) {
  GPS_CHECK(got);
  if (!got) return;
  GPS_CHECK(got->end == end);
  GPS_CHECK(contains(got->message, text));
  GPS_CHECK_EQ(got->element, element);
}

}  // namespace

int main() {
  gst::Snapshot s;
  GPS_CHECK(!engine::ProblemOf(s, true));

  s.free_src_pads = {kFree};
  check(engine::ProblemOf(s, false), End::kRefused,
        "not complete, src pad v.src has no link", "v");
  check(engine::ProblemOf(s, true), End::kRefused, "appeared while running",
        "v");
  s.refused_links = {{{"other", "src", -1}, {"k", "sink"}, "not this one"},
                     {kFree, {"k", "sink"}, "caps do not match"}};
  check(engine::ProblemOf(s, false), End::kRefused,
        "link v.src -> k.sink was refused: caps do not match", "v");

  s.missing_pads = {kMissing};  // the cause of what follows it
  check(engine::ProblemOf(s, true), End::kError, "needs pad dm.audio_%u#0",
        "dm");
  s.failure = gst::BuildError{"m", "boom"};
  check(engine::ProblemOf(s, true), End::kError, "boom", "m");

  const gst::BusEvent error{Kind::kError, "k", "words", "k: words"};
  check(engine::EndOf(error, {}), End::kError, "k: words", "k");
  check(engine::EndOf(error, s), End::kError, "needs pad dm.audio_%u#0", "dm");
  check(engine::EndOf({Kind::kEos, "", "", ""}, {}), End::kEos, "", "");
  for (Kind k : {Kind::kWarning, Kind::kAsyncDone, Kind::kUnknownData}) {
    GPS_CHECK(!engine::EndOf({k, "e", "t", "m"}, s));
  }
  return gps::testing::finish("verdict_test");
}
