// verdict_test.cc – what ends a run, and as what.
// SPDX-License-Identifier: MIT
#include "engine/verdict/verdict.h"

#include "testing/check.h"

using namespace gps;
using End = engine::RunResult::End;
using Kind = gst::BusEvent::Kind;
using gps::testing::contains;

namespace {

const model::SrcPadKey kMissing{"dm", "audio_%u", 0}, kFree{"v", "src", -1};

void check(const std::optional<engine::RunResult>& got, End end,
           const std::string& text, const std::string& element) {
  CHECK(got);
  if (!got) return;
  CHECK(got->end == end);
  CHECK(contains(got->message, text));
  CHECK_EQ(got->element, element);
}

}  // namespace

int main() {
  gst::Snapshot s;
  CHECK(!engine::problemOf(s, true));

  s.freeSrcPads = {kFree};
  check(engine::problemOf(s, false), End::Refused,
        "not complete, src pad v.src has no link", "v");
  check(engine::problemOf(s, true), End::Refused, "appeared while running",
        "v");
  s.refusedLinks = {{{"other", "src", -1}, {"k", "sink"}, "not this one"},
                    {kFree, {"k", "sink"}, "caps do not match"}};
  check(engine::problemOf(s, false), End::Refused,
        "link v.src -> k.sink was refused: caps do not match", "v");

  s.missingPads = {kMissing};  // the cause of what follows it
  check(engine::problemOf(s, true), End::Error, "needs pad dm.audio_%u#0",
        "dm");
  s.failure = gst::BuildError{"m", "boom"};
  check(engine::problemOf(s, true), End::Error, "boom", "m");

  const gst::BusEvent error{Kind::Error, "k", "words", "k: words"};
  check(engine::endOf(error, {}), End::Error, "k: words", "k");
  check(engine::endOf(error, s), End::Error, "needs pad dm.audio_%u#0", "dm");
  check(engine::endOf({Kind::Eos, "", "", ""}, {}), End::Eos, "", "");
  for (Kind k : {Kind::Warning, Kind::AsyncDone, Kind::UnknownData})
    CHECK(!engine::endOf({k, "e", "t", "m"}, s));
  return gps::testing::finish("verdict_test");
}
