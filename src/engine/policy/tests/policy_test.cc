// policy_test.cc – the run verdicts and limits, the validation's settling
// table, completeness.
// SPDX-License-Identifier: MIT
#include "engine/policy/policy.h"

#include <string>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using gps::engine::PadReport;
using gps::engine::Report;
namespace policy = gps::engine::policy;
using gps::engine::RunResult;
using gps::model::Plan;
using S = policy::Settled;

namespace {

Plan::Link Ln(const std::string& src, const std::string& sink) {
  return {{src, "src", -1}, {sink, "sink"}, "", {}};
}

// tee t with two branches; `queued` puts a queue on the first.
Plan Fanout(bool queue_both) {
  Plan p;
  p.elements = {{"v", "videotestsrc", {}, {}},
                {"t", "tee", {}, {}},
                {"q1", queue_both ? "queue" : "identity", {}, {}},
                {"q2", queue_both ? "queue" : "identity", {}, {}},
                {"k1", "fakesink", {}, {}},
                {"k2", "fakesink", {}, {}}};
  p.links = {Ln("v", "t"),
             {{"t", "src_%u", 0}, {"q1", "sink"}, "", {}},
             {{"t", "src_%u", 1}, {"q2", "sink"}, "", {}},
             Ln("q1", "k1"),
             Ln("q2", "k2")};
  return p;
}

}  // namespace

int main() {
  GPS_CHECK(!policy::TimeoutInRange(0));
  GPS_CHECK(!policy::TimeoutInRange(-5));
  GPS_CHECK(policy::TimeoutInRange(1));
  GPS_CHECK(policy::TimeoutInRange(policy::kMaxTimeoutMs));
  GPS_CHECK(!policy::TimeoutInRange(policy::kMaxTimeoutMs + 1));
  // Stopped: as long as something still arrives; not when the sources go on.
  GPS_CHECK(policy::MayFinish(100, 100, false));
  GPS_CHECK(policy::MayFinish(60'000, 2000, true));
  GPS_CHECK(!policy::MayFinish(60'000, 2000, false));
  GPS_CHECK(!policy::MayFinish(3000, 3000, true));
  GPS_CHECK(!policy::MayFinish(policy::kFinishMostMs + 1, 10, true));

  // An import that plays starts its elements, and one of them may make a
  // model's engine first.
  GPS_CHECK_EQ(policy::ImportLimitMs(0), policy::kImportUnplayedMs);
  GPS_CHECK_EQ(policy::ImportLimitMs(500), policy::kValidateStartLimitMs + 500);
  GPS_CHECK(!policy::Verdict(false, false));
  GPS_CHECK(*policy::Verdict(true, true) == RunResult::End::kError);
  GPS_CHECK(*policy::Verdict(false, true) == RunResult::End::kRefused);
  GPS_CHECK(std::get<long>(policy::TimeoutFromText("1000")) == 1000);
  for (const char* bad : {"", "0", "-5", "x", "10x", "86400001"}) {
    GPS_CHECK(gps::testing::Contains(
        std::get<std::string>(policy::TimeoutFromText(bad)),
        "is not valid, use a whole number from 1 to 86400000"));
  }

  GPS_CHECK(!policy::CheckProbe(0) && !policy::CheckProbe(10000) &&
            policy::CheckProbe(-1) && policy::CheckProbe(10001));
  GPS_CHECK(std::get<long>(policy::ProbeFromText("0")) == 0 &&
            std::get<long>(policy::ProbeFromText("500")) == 500);
  for (const char* bad : {"", "-1", "10001", "x", "5x"}) {
    GPS_CHECK_EQ(std::get<std::string>(policy::ProbeFromText(bad)),
                 std::string("--probe-ms must be 0–10000"));
  }

  // A chosen timeout is for all of a validation. Without one the elements have
  // their own time to start: a model's engine is made in minutes.
  GPS_CHECK_EQ(policy::ValidateLimitMs(5000), 5000);
  GPS_CHECK_EQ(policy::ValidateLimitMs(0), 610'000);
  GPS_CHECK_EQ(policy::WaitAfterStartMs(5000, 2000), 3000);
  GPS_CHECK_EQ(policy::WaitAfterStartMs(5000, 9000), 0);
  GPS_CHECK_EQ(policy::WaitAfterStartMs(0, 90'000), 10'000);

  // settled(): the whole table, the live idle branch included.
  policy::Settling s;
  GPS_CHECK(policy::settled(s) == S::kNo);
  s.unknown_at_ms = 100;
  s.elapsed_ms = 550;
  s.ends_have_caps = true;
  GPS_CHECK(policy::settled(s) == S::kNo);  // 450 ms after the dead end
  s.elapsed_ms = 650;
  GPS_CHECK(policy::settled(s) == S::kUnknownDataGrace);
  s.ends_have_caps = false;
  GPS_CHECK(policy::settled(s) == S::kNo);  // another end is still waiting
  policy::Settling live;
  live.live = true;
  live.elapsed_ms = 399;
  live.all_linked_pads_have_caps = true;
  GPS_CHECK(policy::settled(live) == S::kNo);
  live.elapsed_ms = 400;
  GPS_CHECK(policy::settled(live) == S::kLiveCaps);
  live.refused = true;
  GPS_CHECK(policy::settled(live) == S::kNo);
  live = {};
  live.live = true;
  live.all_planned_links_connected = true;
  live.elapsed_ms = 2999;
  GPS_CHECK(policy::settled(live) == S::kNo);
  live.elapsed_ms = 3000;
  GPS_CHECK(policy::settled(live) == S::kLiveIdle);
  live.progress_ms = 1000;  // something was negotiated a second ago
  GPS_CHECK(policy::settled(live) == S::kNo);
  live.elapsed_ms = 4000;
  GPS_CHECK(policy::settled(live) == S::kLiveIdle);
  live.fanout = true;
  GPS_CHECK(policy::settled(live) == S::kNo);
  live.live = false;
  live.fanout = false;
  GPS_CHECK(policy::settled(live) ==
            S::kNo);  // not live: only ASYNC_DONE or EOS ends it
  live.part = true;
  GPS_CHECK(policy::settled(live) == S::kPart);
  live.refused = true;  // that is told
  GPS_CHECK(policy::settled(live) == S::kNo);

  GPS_CHECK_EQ(policy::UnqueuedBranches(Fanout(false)).size(), 2u);
  GPS_CHECK(policy::UnqueuedBranches(Fanout(true)).empty());

  Report r;
  GPS_CHECK(!policy::Complete(r));  // no pads reported
  PadReport src;
  src.is_src = true;
  src.linked = true;
  r.pads = {src};
  GPS_CHECK(policy::Complete(r));
  r.pads[0].temporary_end = true;
  GPS_CHECK(!policy::Complete(r));
  r.pads[0].temporary_end = false;
  r.pads[0].linked = false;
  r.pads[0].spare = true;  // a camera's sound: it plays without
  GPS_CHECK(policy::Complete(r));
  r.part = true;
  GPS_CHECK(!policy::Complete(r));
  r.part = false;
  r.pads[0] = src;
  r.refused = {{{"v", "src", -1}, {"k", "sink"}, "no"}};
  GPS_CHECK(!policy::Complete(r));
  r.refused.clear();
  r.status = Report::Status::kTimeout;
  GPS_CHECK(!policy::Complete(r));
  return gps::testing::Finish("policy_test");
}
