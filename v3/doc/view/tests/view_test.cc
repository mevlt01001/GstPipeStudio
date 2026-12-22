// view_test.cc – doc.view: each box's pads, what a box or link shows, the
// factories a document needs, a reference's file.
// SPDX-License-Identifier: MIT
#include "doc/view/view.h"

#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "doc/diagram/diagram.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"
#include "testing/check.h"

int main() {
  namespace doc = gps::doc;
  using gps::model::Graph;
  const gps::os::TempFolder tmp("gps-v3-view");
  gps::testing::FakeEngine engine;
  engine.Knows("videotestsrc", "<src", {"pattern"});
  engine.Knows("compositor", "<src|sink_%u?");
  doc::Library library(engine);
  gps::os::WriteFileAtomic(
      tmp.path() + "/templates/cam.conf",
      "[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\n\n"
      "[expose:look]\ntarget=v.pattern\n");
  doc::Session s(engine, {tmp.path() + "/templates"});
  GPS_CHECK(!s.Edit([](Graph& g) -> std::optional<std::string> {
    g.Add(Graph::Element{
        "src", "videotestsrc", "", {{"pattern", "ball"}}, {}, {}});
    g.Add(Graph::Element{"mix", "compositor", "", {}, {}, {}});
    g.Add(Graph::Element{"lost", "nosuchthing", "", {}, {}, {}});
    g.Add(Graph::Template{"cam#1",
                          {{"template", "cam"}, {"prop.look", "smpte"}}});
    Graph::Link l;
    l.src = {"src", "src", -1};
    l.sink = {"mix", "sink_%u"};
    l.caps = "video/x-raw";
    l.sink_pad_props = {{"xpos", "10"}};
    g.Add(l);
    return std::nullopt;
  }));

  std::puts("-- pads: an element's templates, a reference's open pads");
  const doc::Pads pads = doc::PadsOf(s, library);
  GPS_CHECK(pads.at("src").size() == 1 && pads.at("mix").size() == 2);
  GPS_CHECK(!pads.contains("lost") && pads.at("cam#1").size() == 1);

  std::puts("-- a box: an element, a reference, nothing");
  const doc::Shown e = doc::BoxShows(s, library, "src");
  const auto* ev = std::get_if<doc::ElementView>(&e);
  GPS_CHECK(ev && ev->info.entry.factory == "videotestsrc" &&
            ev->values.at("pattern") == "ball");
  const doc::Shown r = doc::BoxShows(s, library, "cam#1");
  const auto* rv = std::get_if<doc::ReferenceView>(&r);
  GPS_CHECK(rv && rv->template_name == "cam" &&
            rv->parameters == std::vector<std::string>{"look"} &&
            rv->values.at("look") == "smpte");
  GPS_CHECK(std::holds_alternative<std::monostate>(
      doc::BoxShows(s, library, "lost")));
  GPS_CHECK(std::holds_alternative<std::monostate>(
      doc::BoxShows(s, library, "none")));

  std::puts("-- a link: its caps and its sink pad's values");
  const doc::Shown l = doc::LinkShows(s, library, {"src", "src", -1});
  const auto* lv = std::get_if<doc::LinkView>(&l);
  GPS_CHECK(lv && lv->caps == "video/x-raw" && lv->values.at("xpos") == "10");
  GPS_CHECK(lv && gps::testing::Contains(lv->title, "→"));
  GPS_CHECK(std::holds_alternative<std::monostate>(
      doc::LinkShows(s, library, {"mix", "src", -1})));

  std::puts("-- what a src pad gives");
  GPS_CHECK(doc::OfferOf(s, library, "src", "src").has_value());
  GPS_CHECK(!doc::OfferOf(s, library, "src", "nosuch"));
  GPS_CHECK(!doc::OfferOf(s, library, "none", "src"));

  std::puts("-- factories: the document's and its templates'; a file");
  GPS_CHECK(
      doc::FactoriesOf(s, s.graph()) ==
      (std::vector<std::string>{"compositor", "nosuchthing", "videotestsrc"}));
  GPS_CHECK(doc::TemplatePathOf(s, "cam#1") ==
            tmp.path() + "/templates/cam.conf");
  GPS_CHECK(!doc::TemplatePathOf(s, "src"));
  return gps::testing::Finish("view_test");
}
