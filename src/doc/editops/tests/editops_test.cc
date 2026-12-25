// editops_test.cc – doc.editops: a list of operations run in order, ids for
// what a call makes, the first that cannot be done says which and why.
// SPDX-License-Identifier: MIT
#include "doc/editops/editops.h"

#include <cstdio>
#include <string>
#include <variant>

#include "engine/api/tests/fake.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "testing/check.h"

namespace {

std::variant<gps::doc::Edited, std::string> Run(gps::model::Graph& g,
                                                gps::testing::FakeEngine& e,
                                                const std::string& text) {
  return gps::doc::Apply(g, e, {}, *gps::json::Parse(text),
                         [] { return false; });
}

std::string Why(const std::variant<gps::doc::Edited, std::string>& r) {
  const auto* why = std::get_if<std::string>(&r);
  return why ? *why : "";
}

}  // namespace

int main() {
  using gps::testing::Contains;
  gps::testing::FakeEngine engine;
  engine.Knows("videotestsrc", "<src", {"pattern"});
  engine.Knows("fakesink", "sink");
  gps::model::Graph g;

  std::puts("-- in order: ids name what this call made");
  auto r = Run(g, engine,
               R"([{"op":"add_element","factory":"videotestsrc","id":"a",
                    "props":{"pattern":"ball"}},
                   {"op":"add_element","factory":"fakesink","id":"b"},
                   {"op":"connect","src":"a","sink":"b",
                    "caps":"video/x-raw"}])");
  const auto* done = std::get_if<gps::doc::Edited>(&r);
  GPS_CHECK(done && done->created.size() == 2);
  GPS_CHECK(g.elements().size() == 2 && g.links().size() == 1 &&
            g.links()[0].caps == "video/x-raw");
  GPS_CHECK_EQ(g.elements()[0].props.at("pattern"), std::string("ball"));

  std::puts("-- a stop, also while a command is read");
  engine.import_hangs = true;
  int asked = 0;
  GPS_CHECK(Contains(
      Why(gps::doc::Apply(
          g, engine, {},
          *gps::json::Parse(
              R"([{"op":"add_gst_launch","description":"fakesrc ! fakesink"}])"),
          [&] { return ++asked > 1; })),
      "cancelled"));
  engine.import_hangs = false;

  std::puts("-- made and removed again: not said as made");
  r = Run(g, engine,
          R"([{"op":"add_element","factory":"fakesink","id":"c"},
              {"op":"remove_element","element":"c"}])");
  done = std::get_if<gps::doc::Edited>(&r);
  GPS_CHECK(done && done->created.empty() && g.elements().size() == 2);

  std::puts("-- several twice, with their link; a .conf's text added");
  r = Run(g, engine,
          R"([{"op":"duplicate_element","element":"videotestsrc_0, fakesink_1",
               "id":"v"},
              {"op":"set_property","element":"v","property":"pattern",
               "value":"snow"}])");
  done = std::get_if<gps::doc::Edited>(&r);
  GPS_CHECK(done && done->created.size() == 2 && g.elements().size() == 4 &&
            g.links().size() == 2);
  GPS_CHECK_EQ(g.elements()[2].props.at("pattern"), std::string("snow"));
  GPS_CHECK_EQ(g.elements()[0].props.at("pattern"), std::string("ball"));
  r = Run(g, engine,
          R"([{"op":"add_part","text":
               "[gstpipestudio]\nversion=1\n[element:x]\nfactory=fakesink\n"}])");
  done = std::get_if<gps::doc::Edited>(&r);
  GPS_CHECK(done && done->created.size() == 1 && g.elements().size() == 5);
  GPS_CHECK(Contains(Why(Run(g, engine, R"([{"op":"add_part","text":"x"}])")),
                     "op[0] add_part"));

  std::puts("-- the first that cannot be done: which, and why");
  GPS_CHECK(Contains(Why(Run(g, engine, R"([{"op":"fly"}])")),
                     "op[0] unknown operation \"fly\"; there are clear"));
  GPS_CHECK(Contains(
      Why(Run(g, engine, R"([{"op":"clear"},{"op":"connect","src":"x"}])")),
      "op[1] connect: sink is missing"));
  GPS_CHECK(Contains(Why(Run(g, engine, R"([{"op":"set_property",
      "element":"x","property":"p","value":"1","colour":"red"}])")),
                     "unknown field \"colour\""));
  GPS_CHECK_EQ(Why(Run(g, engine, "[]")), std::string("operations is empty"));
  GPS_CHECK_EQ(Why(gps::doc::Apply(g, engine, {},
                                   *gps::json::Parse(R"([{"op":"clear"}])"),
                                   [] { return true; })),
               std::string("cancelled"));
  return gps::testing::Finish("editops_test");
}
