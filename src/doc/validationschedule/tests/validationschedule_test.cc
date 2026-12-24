// validationschedule_test.cc – the wait, edits one after another, an edit while
// one runs, a late Finished, Cancel and DueNow; with moments of its own, never
// waiting.
// SPDX-License-Identifier: MIT
#include "doc/validationschedule/validationschedule.h"

#include <chrono>
#include <cstdio>
#include <optional>

#include "os/clock/clock.h"
#include "testing/check.h"

using gps::doc::ValidationSchedule;
using std::chrono::milliseconds;

namespace {

bool DueIn(const ValidationSchedule& s, gps::os::Moment now, int ms) {
  const std::optional<milliseconds> in = s.DueIn(now);
  return in && *in == milliseconds(ms);
}

}  // namespace

int main() {
  const gps::os::Moment t0 = gps::os::Now();
  ValidationSchedule s;
  const int wait = static_cast<int>(ValidationSchedule::kWait.count());

  std::puts("-- nothing due at first; an edit is due after the wait");
  GPS_CHECK(!s.DueIn(t0) && !s.running());
  s.Edited(t0);
  GPS_CHECK(DueIn(s, t0, wait));
  GPS_CHECK(DueIn(s, t0 + milliseconds(10), wait - 10));
  GPS_CHECK(DueIn(s, t0 + milliseconds(100), 0));  // late: now

  std::puts("-- edits one after another: the last one waits");
  s.Edited(t0 + milliseconds(20));
  GPS_CHECK(DueIn(s, t0 + milliseconds(20), wait));

  std::puts("-- started: nothing due while it runs");
  const int first = s.Started();
  GPS_CHECK(s.running() && !s.DueIn(t0 + milliseconds(500)));
  GPS_CHECK(!s.cancel_wanted());

  std::puts("-- an edit while it runs: cancel it, then one after the wait");
  s.Edited(t0 + milliseconds(30));
  GPS_CHECK(s.cancel_wanted() && !s.DueIn(t0 + milliseconds(30)));
  s.Finished(first);
  GPS_CHECK(!s.running() && !s.cancel_wanted());
  GPS_CHECK(DueIn(s, t0 + milliseconds(40), wait - 10));

  std::puts("-- a late Finished of an earlier run changes nothing");
  const int second = s.Started();
  GPS_CHECK(second != first);
  s.Finished(first);
  GPS_CHECK(s.running());
  s.Finished(second);
  GPS_CHECK(!s.running() && !s.DueIn(t0 + milliseconds(500)));

  std::puts("-- DueNow: at once, and it cancels one that runs");
  s.DueNow();
  GPS_CHECK(DueIn(s, t0, 0));
  const int third = s.Started();
  s.DueNow();
  GPS_CHECK(s.cancel_wanted() && !s.DueIn(t0));
  s.Finished(third);
  GPS_CHECK(DueIn(s, t0, 0));

  std::puts("-- Cancel: none is due; one that runs is cancelled");
  s.Cancel();
  GPS_CHECK(!s.DueIn(t0) && !s.cancel_wanted());
  const int fourth = s.Started();
  s.Cancel();
  GPS_CHECK(s.cancel_wanted());
  s.Finished(fourth);
  GPS_CHECK(!s.DueIn(t0 + milliseconds(500)) && !s.running());

  std::puts("-- from somewhere else: nothing makes one due but Asked");
  s.DueNow();
  s.Hold(true);
  GPS_CHECK(s.held() && !s.DueIn(t0));
  s.DueNow();
  s.Edited(t0);
  GPS_CHECK(!s.DueIn(t0 + milliseconds(500)));
  s.Asked();
  GPS_CHECK(!s.held() && DueIn(s, t0, 0));
  s.Edited(t0);
  GPS_CHECK(DueIn(s, t0, wait));
  s.Cancel();

  std::puts("-- one that takes long: the next waits longer, but not for ever");
  s.Took(100);
  GPS_CHECK(s.Wait() == ValidationSchedule::kWait);
  s.Took(4000);
  s.Edited(t0);
  GPS_CHECK(DueIn(s, t0, 1000));
  s.Took(90'000);
  GPS_CHECK(s.Wait() == ValidationSchedule::kLongestWait);
  s.DueNow();
  GPS_CHECK(DueIn(s, t0, 0));
  return gps::testing::Finish("validationschedule_test");
}
