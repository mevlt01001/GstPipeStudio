// importing_test.cc – which caps filters become a link's caps, and what the
// document keeps.
// SPDX-License-Identifier: MIT
#include "doc/importing/importing.h"

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "model/plan/plan.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
using model::Plan;

namespace {

Plan::Link Ln(const std::string& src, const std::string& sink) {
  return {{src, "src", -1}, {sink, "sink"}, "", {}};
}
Plan::Element Filter(const std::string& name,
                     std::map<std::string, std::string> props = {
                         {"caps", "video/x-raw"}}) {
  return {name, "capsfilter", std::move(props), {}};
}

// v ! <filters> ! k
model::Imported Chain(const std::vector<Plan::Element>& filters) {
  model::Imported i;
  i.native_name = "pipeline3";
  i.next = 9;
  i.plan.elements.push_back({"v", "videotestsrc", {{"pattern", "ball"}}, {}});
  for (const auto& f : filters) i.plan.elements.push_back(f);
  i.plan.elements.push_back({"k", "fakesink", {}, {}});
  for (size_t e = 1; e < i.plan.elements.size(); ++e) {
    i.plan.links.push_back(
        Ln(i.plan.elements[e - 1].name, i.plan.elements[e].name));
  }
  return i;
}

}  // namespace

int main() {
  // A caps filter goes, its caps stay on the link; the rest of the document is
  // as imported.
  auto g = doc::GraphOf(Chain({Filter("f")}));
  GPS_CHECK(g.elements().size() == 2 && g.links().size() == 1);
  GPS_CHECK(g.links()[0].src.element == "v" &&
            g.links()[0].sink == (model::SinkPadKey{"k", "sink"}) &&
            g.links()[0].caps == "video/x-raw");
  GPS_CHECK_EQ(g.header().name, std::string("pipeline3"));
  GPS_CHECK(g.header().next == 9 && !g.header().complete);
  GPS_CHECK_EQ(g.Find("v")->props.at("pattern"), std::string("ball"));

  // Two in a row: a link holds one caps, so the second stays an element.
  g = doc::GraphOf(Chain(
      {Filter("f1"), Filter("f2", {{"caps", "video/x-raw, width=(int)8"}})}));
  GPS_CHECK(g.elements().size() == 3 && g.links().size() == 2 && g.Find("f2") &&
            !g.Find("f1"));
  GPS_CHECK(g.links()[0].caps == "video/x-raw" &&
            g.links()[0].sink.element == "f2" && g.links()[1].caps.empty());

  // A filter that is more than its caps, or not between two links, stays.
  for (const auto& kept :
       {Filter("f", {{"caps", "video/x-raw"}, {"silent", "true"}}),
        Filter("f", {{"caps", ""}}), Filter("f", {})}) {
    GPS_CHECK(doc::GraphOf(Chain({kept})).Find("f") != nullptr);
  }
  auto open = Chain({Filter("f")});
  open.plan.links.pop_back();
  GPS_CHECK(doc::GraphOf(open).Find("f") != nullptr);

  // Request pads are kept, the linked and the free ones.
  auto pads = Chain({});
  pads.plan.elements[0].request_src["src_%u"] = 2;
  pads.request_sink["k"]["sink_%u"] = 3;
  g = doc::GraphOf(pads);
  GPS_CHECK(g.Find("v")->request_src.at("src_%u") == 2 &&
            g.Find("k")->request_sink.at("sink_%u") == 3);
  return gps::testing::Finish("importing_test");
}
