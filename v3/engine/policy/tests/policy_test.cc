// policy_test.cc – the run verdicts and limits, the validation's settling
// table, completeness.
// SPDX-License-Identifier: MIT
#include "engine/policy/policy.h"

#include "testing/check.h"

using namespace gps::engine;
using gps::model::Plan;
using S = policy::Settled;

namespace {

Plan::Link ln(const std::string& src, const std::string& sink) {
  return {{src, "src", -1}, {sink, "sink"}, "", {}};
}

// tee t with two branches; `queued` puts a queue on the first.
Plan fanout(bool queueBoth) {
  Plan p;
  p.elements = {{"v", "videotestsrc", {}, {}},
                {"t", "tee", {}, {}},
                {"q1", queueBoth ? "queue" : "identity", {}, {}},
                {"q2", queueBoth ? "queue" : "identity", {}, {}},
                {"k1", "fakesink", {}, {}},
                {"k2", "fakesink", {}, {}}};
  p.links = {ln("v", "t"),
             {{"t", "src_%u", 0}, {"q1", "sink"}, "", {}},
             {{"t", "src_%u", 1}, {"q2", "sink"}, "", {}},
             ln("q1", "k1"),
             ln("q2", "k2")};
  return p;
}

}  // namespace

int main() {
  CHECK(!policy::timeoutInRange(0));
  CHECK(!policy::timeoutInRange(-5));
  CHECK(policy::timeoutInRange(1));
  CHECK(policy::timeoutInRange(policy::kMaxTimeoutMs));
  CHECK(!policy::timeoutInRange(policy::kMaxTimeoutMs + 1));
  CHECK(!policy::verdict(false, false));
  CHECK(*policy::verdict(true, true) == RunResult::End::Error);
  CHECK(*policy::verdict(false, true) == RunResult::End::Refused);
  CHECK(std::get<long>(policy::timeoutFromText("1000")) == 1000);
  for (const char* bad : {"", "0", "-5", "x", "10x", "86400001"})
    CHECK(gps::testing::contains(
        std::get<std::string>(policy::timeoutFromText(bad)),
        "is not valid, use a whole number from 1 to 86400000"));

  CHECK(!policy::checkProbe(0) && !policy::checkProbe(10000) &&
        policy::checkProbe(-1) && policy::checkProbe(10001));
  CHECK(std::get<long>(policy::probeFromText("0")) == 0 &&
        std::get<long>(policy::probeFromText("500")) == 500);
  for (const char* bad : {"", "-1", "10001", "x", "5x"})
    CHECK_EQ(std::get<std::string>(policy::probeFromText(bad)),
             std::string("--probe-ms must be 0–10000"));

  // settled(): the table v2 session.cpp ran inline, the live idle branch
  // included (v2 never tested it).
  policy::Settling s;
  CHECK(policy::settled(s) == S::No);
  s.unknownAtMs = 100;
  s.elapsedMs = 550;
  s.endsHaveCaps = true;
  CHECK(policy::settled(s) == S::No);  // 450 ms after the dead end
  s.elapsedMs = 650;
  CHECK(policy::settled(s) == S::UnknownDataGrace);
  s.endsHaveCaps = false;
  CHECK(policy::settled(s) == S::No);  // another end is still waiting
  policy::Settling live;
  live.live = true;
  live.elapsedMs = 399;
  live.allLinkedPadsHaveCaps = true;
  CHECK(policy::settled(live) == S::No);
  live.elapsedMs = 400;
  CHECK(policy::settled(live) == S::LiveCaps);
  live.refused = true;
  CHECK(policy::settled(live) == S::No);
  live = {};
  live.live = true;
  live.allPlannedLinksConnected = true;
  live.elapsedMs = 1499;
  CHECK(policy::settled(live) == S::No);
  live.elapsedMs = 1500;
  CHECK(policy::settled(live) == S::LiveIdle);
  live.fanout = true;
  CHECK(policy::settled(live) == S::No);
  live.live = false;
  live.fanout = false;
  CHECK(policy::settled(live) ==
        S::No);  // not live: only ASYNC_DONE or EOS ends it

  CHECK(policy::unqueuedMultiSinkFanout(fanout(false)));
  CHECK(!policy::unqueuedMultiSinkFanout(fanout(true)));

  Report r;
  CHECK(!policy::complete(r));  // no pads reported
  PadReport src;
  src.isSrc = true;
  src.linked = true;
  r.pads = {src};
  CHECK(policy::complete(r));
  r.pads[0].temporaryEnd = true;
  CHECK(!policy::complete(r));
  r.pads[0].temporaryEnd = false;
  r.refused = {{{"v", "src", -1}, {"k", "sink"}, "no"}};
  CHECK(!policy::complete(r));
  r.refused.clear();
  r.status = Report::Status::Timeout;
  CHECK(!policy::complete(r));
  return gps::testing::finish("policy_test");
}
