// plan_test.cc – the structure rules of a Plan (v2 graph validate, plan_test
// confErrors).
// SPDX-License-Identifier: MIT
#include "model/plan/plan.h"

#include <string>

#include "testing/check.h"

using gps::model::check;
using gps::model::CheckValues;
using gps::model::Plan;
using gps::testing::contains;

namespace {

Plan chain() {
  Plan p;
  p.elements = {{"src", "videotestsrc", {{"num-buffers", "3"}}, {}},
                {"conv", "videoconvert", {}, {}},
                {"out", "fakesink", {}, {}}};
  p.links = {{{"src", "src"}, {"conv", "sink"}, "", {}},
             {{"conv", "src"}, {"out", "sink"}, "", {}}};
  p.params = {{"frames", "src", "num-buffers"}};
  return p;
}

std::string why(const Plan& p) {
  const auto e = check(p);
  return e ? e->message : "";
}

}  // namespace

int main() {
  GPS_CHECK(!check(chain()));
  GPS_CHECK(chain() == chain());

  Plan p = chain();
  p.elements[1].name = "a-b";
  GPS_CHECK(contains(why(p), "bad element name"));

  p = chain();
  p.elements[2].factory = "";
  GPS_CHECK(contains(why(p), "no factory"));

  p = chain();
  p.elements[2].name = "src";
  GPS_CHECK(contains(why(p), "two elements"));

  p = chain();
  p.links[1].sink.element = "nobody";
  GPS_CHECK(contains(why(p), "missing element"));

  p = chain();
  p.links.push_back({{"src", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(contains(why(p), "src pad src.src has two links"));

  // An Always sink pad takes one link; a Request template takes many.
  p = chain();
  p.elements.push_back({"two", "videotestsrc", {}, {}});
  p.links.push_back({{"two", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(contains(why(p), "sink pad out.sink has two links"));
  p.links.back().sink = {"out", "sink_%u"};
  p.links[1].sink = {"out", "sink_%u"};
  GPS_CHECK(!check(p));

  p = chain();
  p.links.push_back({{"out", "src"}, {"conv", "sink_%u"}, "", {}});
  GPS_CHECK(contains(why(p), "cycle"));

  p = chain();
  p.params.push_back({"frames", "src", "pattern"});
  GPS_CHECK(contains(why(p), "named twice"));
  p = chain();
  p.params[0].element = "nobody";
  GPS_CHECK(contains(why(p), "missing element"));

  p = chain();
  p.elements[0].request_src["src_%u"] = -1;
  GPS_CHECK(contains(why(p), "negative"));

  // Values: only the names are checked here.
  GPS_CHECK(!CheckValues(chain(), {{"frames", "abc"}}));
  const auto unknown = CheckValues(chain(), {{"nope", "1"}});
  GPS_CHECK(unknown && contains(unknown->message, "unknown parameter: nope"));
  return gps::testing::finish("plan_test");
}
