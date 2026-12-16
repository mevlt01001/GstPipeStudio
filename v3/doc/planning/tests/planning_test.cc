// planning_test.cc – which part of a document runs.
// SPDX-License-Identifier: MIT
#include "doc/planning/planning.h"

#include <cstddef>
#include <string>
#include <variant>

#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
using gps::testing::Contains;

namespace {

model::Graph Document() {
  model::Graph g;
  g.SetHeader({"demo", true, 3, 2});
  g.Add(model::Graph::Element{"src",
                              "videotestsrc",
                              "t1",
                              {{"num-buffers", "3"}},
                              {},
                              {{"sink_%u", 2}}});
  g.Add(model::Graph::Element{"out", "fakesink", "", {}, {}, {}});
  g.Add(model::Graph::Link{{"src", "src"}, {"out", "sink"}, "video/x-raw", {}});
  g.Add(model::Graph::Expose{"frames", "src", "num-buffers"});
  g.Add(model::Graph::Template{"t1",
                               {{"template", "Source"}, {"revision", "1"}}});
  return g;
}

}  // namespace

int main() {
  // Presentation goes, the rest stays as it is; a copy whose members are
  // present is bookkeeping only.
  auto r = doc::PlanOf(Document());
  GPS_CHECK(std::holds_alternative<model::Plan>(r));
  const model::Plan p = std::get<model::Plan>(r);
  GPS_CHECK_EQ(p.elements.size(), size_t(2));
  GPS_CHECK_EQ(p.elements[0].props.at("num-buffers"), std::string("3"));
  GPS_CHECK(p.links[0].src == (model::SrcPadKey{"src", "src"}));
  GPS_CHECK_EQ(p.links[0].caps, std::string("video/x-raw"));
  GPS_CHECK(p.params[0] ==
            (model::Plan::Param{"frames", "src", "num-buffers"}));

  // A template copy with no members is a reference: PlanOf refuses it until
  // doc.templates opened it.
  model::Graph ref = Document();
  ref.Add(model::Graph::Template{"t2", {{"template", "Blur"}}});
  auto refused = doc::PlanOf(ref);
  GPS_CHECK(
      std::holds_alternative<model::PlanError>(refused) &&
      Contains(std::get<model::PlanError>(refused).message, "template Blur"));

  // The structure rules are applied.
  model::Graph cyc = Document();
  cyc.Add(model::Graph::Link{{"out", "src"}, {"src", "sink"}, "", {}});
  auto bad = doc::PlanOf(cyc);
  GPS_CHECK(std::holds_alternative<model::PlanError>(bad) &&
            Contains(std::get<model::PlanError>(bad).message, "cycle"));

  // An unsaved document has no folder: references are looked for in the
  // libraries only.
  auto open = doc::PlanOfDocument(ref, "", {"/nowhere"});
  GPS_CHECK(std::holds_alternative<std::string>(open) &&
            Contains(std::get<std::string>(open),
                     "template Blur: not found in /nowhere"));
  GPS_CHECK(std::holds_alternative<model::Plan>(
      doc::PlanOfDocument(Document(), "", {})));

  // What a source leads to: the rest goes, with its links and parameters.
  model::Graph loose = Document();
  loose.Add(model::Graph::Element{"mix", "compositor", "", {}, {}, {}});
  loose.Add(model::Graph::Element{"far", "fakesink", "", {}, {}, {}});
  loose.Add(model::Graph::Link{{"mix", "src"}, {"far", "sink"}, "", {}});
  loose.Add(model::Graph::Expose{"drop", "far", "sync"});
  const auto is_source = [](const std::string& factory) {
    return factory == "videotestsrc";
  };
  GPS_CHECK(
      doc::Reached(std::get<model::Plan>(doc::PlanOf(loose)), is_source) == p);
  GPS_CHECK(doc::Reached(p, [](const std::string&) { return false; }) ==
            model::Plan{});
  return gps::testing::Finish("planning_test");
}
