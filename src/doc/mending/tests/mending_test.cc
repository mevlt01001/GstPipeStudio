// mending_test.cc – what helps stays, what does not goes again, and it ends.
// The engine is one that knows which formats meet.
// SPDX-License-Identifier: MIT
#include "doc/mending/mending.h"

#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

using gps::doc::Mended;
using gps::engine::Diagnostic;
using gps::engine::Report;
using gps::model::Graph;
using gps::model::Plan;

const gps::engine::CancelToken kNever;

// A document "a ! b" of these factories, with these caps on the link.
void Two(gps::doc::Session& session, const std::string& from,
         const std::string& to, const std::string& caps) {
  session.Edit([&](Graph& g) -> std::optional<std::string> {
    g.Add(Graph::Element{from + "_0", from, "", {}, {}, {}});
    g.Add(Graph::Element{to + "_1", to, "", {}, {}, {}});
    g.Add(Graph::Link{{from + "_0", "src", -1}, {to + "_1", "sink"}, caps, {}});
    return std::nullopt;
  });
}

Mended MendedOf(gps::doc::Session& session, gps::testing::FakeEngine& engine) {
  const auto r = gps::doc::Mend(session, engine, kNever);
  GPS_CHECK(std::holds_alternative<Mended>(r));
  return std::holds_alternative<Mended>(r) ? std::get<Mended>(r) : Mended{};
}

// "a -> b [caps]" for each link.
std::string Links(const Graph& g) {
  std::string out;
  for (const Graph::Link& l : g.links()) {
    out += (out.empty() ? "" : ", ") + l.src.element + " -> " + l.sink.element +
           (l.caps.empty() ? "" : " [" + l.caps + "]");
  }
  return out;
}

}  // namespace

int main() {
  gps::testing::FakeEngine engine;
  engine.Knows("camera", "<src");
  engine.Knows("mic", "<src");
  engine.Knows("convert", "sink|<src");
  engine.Knows("scale", "sink|<src");
  engine.Knows("grey", "sink");
  engine.Knows("small", "sink");
  engine.Knows("never", "sink");
  // Every link into "grey" has to come from a convert, into "small" from a
  // scale that comes from a convert; nothing satisfies "never", though a
  // convert is always said to.
  int checks = 0;
  engine.on_validate = [&checks](const Plan& plan,
                                 const gps::engine::CancelToken&) {
    ++checks;
    const auto factory = [&plan](const std::string& name) {
      return plan.Find(name)->factory;
    };
    Report r;
    const auto bad = [&r](const Plan::Link& l, const std::string& between) {
      const std::string why = l.src.element + " does not fit";
      r.status = Report::Status::kError;
      r.message = why;
      r.refused.push_back({l.src, l.sink, why});
      r.diagnostics.push_back(Diagnostic{l.src.element,
                                         gps::model::PadText(l.src),
                                         why,
                                         true,
                                         {between},
                                         !l.caps.empty()});
    };
    for (const Plan::Link& l : plan.links) {
      const std::string from = factory(l.src.element);
      const std::string to = factory(l.sink.element);
      if (to == "grey" && from != "convert") bad(l, "convert");
      if (to == "small" && from == "convert") bad(l, "scale");
      if (to == "small" && from != "convert" && from != "scale") {
        bad(l, "convert");
      }
      if (to == "never") bad(l, "convert");
    }
    return r;
  };

  std::puts("-- one helps: it stays, on the side of the caps that asks");
  gps::doc::Session one(engine, {});
  Two(one, "camera", "grey", "video/x-raw,format=GRAY8");
  Mended m = MendedOf(one, engine);
  GPS_CHECK(m.made == std::vector<std::string>{"Put convert behind camera_0"});
  GPS_CHECK(m.left.empty());
  GPS_CHECK_EQ(Links(one.graph()),
               std::string("convert_0 -> grey_1 [video/x-raw,format=GRAY8], "
                           "camera_0 -> convert_0"));

  std::puts("-- it takes two: both stay");
  gps::doc::Session two(engine, {});
  Two(two, "camera", "small", "");
  m = MendedOf(two, engine);
  GPS_CHECK_EQ(m.made.size(), 2U);
  GPS_CHECK(m.left.empty() && two.graph().elements().size() == 4);

  std::puts("-- none helps: it goes again, and what was wrong is told");
  gps::doc::Session none(engine, {});
  Two(none, "camera", "never", "");
  const Graph was = none.graph();
  checks = 0;
  m = MendedOf(none, engine);
  GPS_CHECK(m.made.empty() && checks == 2);
  GPS_CHECK(m.left.size() == 1 && m.left[0].element == "camera_0");
  GPS_CHECK_EQ(Links(none.graph()), Links(was));
  GPS_CHECK_EQ(none.graph().elements().size(), was.elements().size());

  std::puts("-- beside it another link is mended all the same");
  Two(none, "mic", "grey", "");
  m = MendedOf(none, engine);
  GPS_CHECK(m.made == std::vector<std::string>{"Put convert behind mic_0"});
  GPS_CHECK(m.left.size() == 1 && m.left[0].element == "camera_0");
  return gps::testing::Finish("mending_test");
}
