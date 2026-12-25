// remedy_test.cc – what the engine says of a trouble becomes an edit of the
// document that is its own.
// SPDX-License-Identifier: MIT
#include "doc/remedy/remedy.h"

#include <cstdio>
#include <optional>
#include <string>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "testing/check.h"

using gps::doc::Editor;
using gps::doc::PutBehind;
using gps::doc::Remedy;
using gps::doc::RemedyOf;
using gps::doc::SetTo;
using gps::model::Graph;

int main() {
  gps::testing::FakeEngine engine;
  engine.Knows("v1", "<src");
  engine.Knows("queue", "sink|<src", {"leaky"});
  engine.Knows("identity", "sink|<src");
  Graph g;
  for (const char* name : {"v1", "queue"}) {
    g.Add(Graph::Element{name, name, "", {}, {}, {}});
  }
  g.Add(Graph::Link{{"v1", "src", -1}, {"queue", "sink"}, "video/x-raw", {}});

  std::puts("-- two formats that do not meet: the element that makes them");
  gps::engine::Diagnostic d{
      "v1", "src", "v1 gives I420, but …", true, {"identity", "tee"}, true};
  const std::optional<Remedy> between = RemedyOf(d);
  GPS_CHECK(between == Remedy(PutBehind{"identity", {"v1", "src", -1}, true}));
  GPS_CHECK_EQ(WordOf(*between), "Put identity behind v1");
  GPS_CHECK_EQ(WordThere(*between), "Put identity there");
  GPS_CHECK(Fits(*between, g));
  Editor editor(g, engine);
  GPS_CHECK(!Do(editor, *between));
  GPS_CHECK(g.links().size() == 2 && g.links()[0].src.element == "identity_0" &&
            g.links()[0].caps == "video/x-raw" && g.links()[1].caps.empty());

  std::puts("-- several outputs of one element: one of them behind each");
  Graph f;
  for (const char* name : {"v1", "v2", "queue"}) {
    f.Add(Graph::Element{
        name, name == std::string("queue") ? name : "v1", "", {}, {}, {}});
  }
  f.Add(Graph::Link{{"v1", "src", -1}, {"queue", "sink"}, "", {}});
  const Remedy one = PutBehind{"queue", {"v1", "src", -1}};
  const Remedy two = PutBehind{"queue", {"v1", "other", -1}};
  GPS_CHECK(Together(one, one) == one && Together(one, std::nullopt) == one);
  GPS_CHECK(Together(one, PutBehind{"queue", {"v2", "src", -1}}) == one);
  const Remedy both = *Together(one, two);
  GPS_CHECK_EQ(WordOf(both), "Put a queue in each branch of v1");
  GPS_CHECK_EQ(WordThere(both), "Put a queue in each");
  GPS_CHECK(!Fits(both, f));  // v1 has no link at "other"
  GPS_CHECK_EQ(FactoriesOf(both).size(), 1u);

  std::puts("-- nothing is known to help, or it is not in this document");
  d.between.clear();
  GPS_CHECK(!RemedyOf(d));
  GPS_CHECK(!RemedyOf(gps::engine::Explanation{}));
  GPS_CHECK(!Fits(PutBehind{"queue", {"in_a_template", "src", -1}}, g));
  GPS_CHECK(!Fits(SetTo{"in_a_template", "sync", "false"}, g));

  std::puts("-- what holds a run up");
  gps::engine::Explanation slow;
  slow.remedy = gps::engine::QueueAfter{{"v1", "src", -1}};
  GPS_CHECK(RemedyOf(slow) == Remedy(PutBehind{"queue", {"v1", "src", -1}}));
  slow.remedy = gps::engine::SetProperty{"queue", "leaky", "downstream"};
  const std::optional<Remedy> set = RemedyOf(slow);
  GPS_CHECK_EQ(WordOf(*set), "Set leaky to downstream");
  GPS_CHECK(Fits(*set, g));
  GPS_CHECK(!Do(editor, *set));
  GPS_CHECK_EQ(g.Find("queue")->props.at("leaky"), "downstream");
  return gps::testing::Finish("remedy_test");
}
