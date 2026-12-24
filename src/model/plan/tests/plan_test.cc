// plan_test.cc – the structure rules of a Plan.
// SPDX-License-Identifier: MIT
#include "model/plan/plan.h"

#include <string>

#include "testing/check.h"

using gps::model::Check;
using gps::model::CheckValues;
using gps::model::Plan;
using gps::testing::Contains;

namespace {

Plan Chain() {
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
  const auto e = Check(p);
  return e ? e->message : "";
}

}  // namespace

int main() {
  GPS_CHECK(!Check(Chain()));
  GPS_CHECK(Chain() == Chain());

  Plan p = Chain();
  p.elements[1].name = "a-b";
  GPS_CHECK(Contains(why(p), "bad element name"));

  p = Chain();
  p.elements[2].factory = "";
  GPS_CHECK(Contains(why(p), "no factory"));

  p = Chain();
  p.elements[2].name = "src";
  GPS_CHECK(Contains(why(p), "two elements"));

  p = Chain();
  p.links[1].sink.element = "nobody";
  GPS_CHECK(Contains(why(p), "missing element"));

  p = Chain();
  p.links.push_back({{"src", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(Contains(why(p), "src pad src.src has two links"));

  // An Always sink pad takes one link; a Request template takes many.
  p = Chain();
  p.elements.push_back({"two", "videotestsrc", {}, {}});
  p.links.push_back({{"two", "src"}, {"out", "sink"}, "", {}});
  GPS_CHECK(Contains(why(p), "sink pad out.sink has two links"));
  p.links.back().sink = {"out", "sink_%u"};
  p.links[1].sink = {"out", "sink_%u"};
  GPS_CHECK(!Check(p));

  p = Chain();
  p.links.push_back({{"out", "src"}, {"conv", "sink_%u"}, "", {}});
  GPS_CHECK(Contains(why(p), "cycle"));

  p = Chain();
  p.params.push_back({"frames", "src", "pattern"});
  GPS_CHECK(Contains(why(p), "named twice"));
  p = Chain();
  p.params[0].element = "nobody";
  GPS_CHECK(Contains(why(p), "missing element"));

  p = Chain();
  p.elements[0].request_src["src_%u"] = -1;
  GPS_CHECK(Contains(why(p), "negative"));

  // Values: only the names are checked here.
  GPS_CHECK(!CheckValues(Chain(), {{"frames", "abc"}}));
  const auto unknown = CheckValues(Chain(), {{"nope", "1"}});
  GPS_CHECK_EQ(unknown ? unknown->message : "",
               "unknown parameter: nope. This pipeline has these: frames");
  p = Chain();
  p.params.clear();
  const auto none = CheckValues(p, {{"nope", "1"}});
  GPS_CHECK(none && Contains(none->message, "This pipeline has none"));
  return gps::testing::Finish("plan_test");
}
