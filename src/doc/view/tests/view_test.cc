// view_test.cc – doc.view: each box's pads, what a box or link shows, the
// factories a document needs, a reference's file.
// SPDX-License-Identifier: MIT
#include "doc/view/view.h"

#include <cstdio>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/diagram/diagram.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

int main() {
  namespace doc = gps::doc;
  using gps::model::Graph;
  const gps::os::TempFolder tmp("gps-view");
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
            ev->values.at("pattern") == "ball" &&
            ev->kind == gps::model::Kind::kSource);
  const auto kinds = doc::KindsOf(s, library, {"videotestsrc"});  // the user's
  GPS_CHECK(kinds.at("src") == gps::model::Kind::kOwn &&
            !kinds.contains("lost"));
  const doc::Shown r = doc::BoxShows(s, library, "cam#1");
  const auto* rv = std::get_if<doc::ReferenceView>(&r);
  GPS_CHECK(rv && rv->template_name == "cam" &&
            rv->parameters == std::vector<std::string>{"look"} &&
            rv->values.at("look") == "smpte");
  const doc::Shown lost = doc::BoxShows(s, library, "lost");
  const auto* uv = std::get_if<doc::UnknownView>(&lost);
  GPS_CHECK(uv && uv->name == "lost" && !uv->factory.empty());
  GPS_CHECK(std::holds_alternative<std::monostate>(
      doc::BoxShows(s, library, "none")));

  std::puts("-- what is set from outside, by the name it is shown by");
  GPS_CHECK(!s.Edit([](Graph& g) -> std::optional<std::string> {
    g.Add(Graph::Expose{"picture", "src", "pattern"});
    g.Add(Graph::Expose{"camera", "cam#1", "v.pattern"});
    return std::nullopt;
  }));
  const doc::Shown out = doc::BoxShows(s, library, "src");
  GPS_CHECK(std::get<doc::ElementView>(out).outside ==
            (doc::Values{{"pattern", "picture"}}));
  const doc::Shown through = doc::BoxShows(s, library, "cam#1");
  GPS_CHECK(std::get<doc::ReferenceView>(through).outside ==
            (doc::Values{{"look", "camera"}}));
  GPS_CHECK(doc::ParametersOf(s) == (doc::Values{{"picture", "src.pattern"},
                                                 {"camera", "cam#1.look"}}));

  std::puts("-- a link: its caps and its sink pad's values");
  const doc::Shown l = doc::LinkShows(s, library, {"src", "src", -1});
  const auto* lv = std::get_if<doc::LinkView>(&l);
  GPS_CHECK(lv && lv->caps == "video/x-raw" && lv->values.at("xpos") == "10");
  GPS_CHECK(lv && gps::testing::Contains(lv->title, "→"));
  GPS_CHECK(std::holds_alternative<std::monostate>(
      doc::LinkShows(s, library, {"mix", "src", -1})));

  std::puts("-- what flowed, on the document's own links");
  GPS_CHECK(doc::FlowsOf(s).empty());
  std::string inside = "none";  // the name the template's element got
  engine.on_validate = [&](const gps::model::Plan&,
                           const gps::engine::CancelToken&) {
    gps::engine::Report report;
    report.diagnostics = {{inside, "src", "it does not fit"}};
    for (const auto& [element, caps] :
         {std::pair(std::string("src"), "video/x-raw, width=(int)320"),
          std::pair(inside, "video/x-raw, width=(int)64")}) {
      gps::engine::PadReport pad;
      pad.element = element;
      pad.pad = pad.identity = "src";
      pad.is_src = true;
      pad.caps = caps;
      report.pads.push_back(pad);
    }
    return report;
  };
  GPS_CHECK(!s.Edit([](Graph& g) -> std::optional<std::string> {
    Graph::Link l;
    l.src = {"cam#1", "v.src", -1};
    l.sink = {"mix", "sink_%u"};
    g.Add(l);
    return std::nullopt;
  }));
  for (const auto& [name, box] : s.Owners()) {
    if (box == "cam#1") inside = name;
  }
  const gps::engine::CancelToken never;
  GPS_CHECK(std::holds_alternative<doc::Validation>(s.Validate(never)));
  const auto flows = doc::FlowsOf(s);
  GPS_CHECK_EQ(flows.size(), 2U);
  GPS_CHECK(flows.at({"src", "src", -1}) == "video/x-raw, width=(int)320");
  GPS_CHECK(flows.at({"cam#1", "v.src", -1}) == "video/x-raw, width=(int)64");
  GPS_CHECK(doc::RefusedOf(s) ==
            (std::set<gps::model::SrcPadKey>{{"cam#1", "v.src", -1}}));
  const doc::Shown flowed = doc::LinkShows(s, library, {"src", "src", -1});
  GPS_CHECK(std::get<doc::LinkView>(flowed).flowed ==
            "video/x-raw, width=(int)320");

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
