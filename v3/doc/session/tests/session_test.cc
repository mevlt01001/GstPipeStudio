// session_test.cc – a document's life: edit, validate, save, open.
// SPDX-License-Identifier: MIT
#include "doc/session/session.h"

#include <stdlib.h>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace model = gps::model;
namespace os = gps::os;
namespace testing = gps::testing;
using doc::Session;
using doc::Validation;
using gps::testing::contains;
using model::Graph;
using model::Plan;

namespace {

using Why = std::optional<std::string>;

Why AddElement(Session& s, const std::string& name,
               const std::string& factory) {
  return s.edit([&](Graph& g) -> Why {
    g.add(Graph::Element{name, factory, "", {}, {}, {}});
    return std::nullopt;
  });
}

Validation validated(Session& s) {
  auto r = s.validate(engine::CancelToken{});
  GPS_CHECK(std::holds_alternative<Validation>(r));
  return std::holds_alternative<Validation>(r) ? std::get<Validation>(r)
                                               : Validation{};
}

bool says(const Why& why, const std::string& text) {
  if (why && !contains(*why, text)) std::printf("   said: %s\n", why->c_str());
  return why && contains(*why, text);
}

}  // namespace

int main() {
  os::TempFolder folder("gps-session");
  const std::string file = folder.path() + "/a.conf";
  testing::FakeEngine engine;
  engine.knows("videotestsrc", "<src");
  engine.knows("fakesink", "sink");
  Plan played;
  int times = 0;
  engine.on_validate = [&](const Plan& plan, const engine::CancelToken&) {
    played = plan;
    ++times;
    engine::Report r;
    r.complete = true;
    return r;
  };
  Session s(engine, {folder.path() + "/library"});

  std::puts("-- edit: all or nothing; a change takes the last validation away");
  GPS_CHECK(s.path().empty() && !s.modified() && !s.validation());
  GPS_CHECK(!AddElement(s, "v", "videotestsrc"));
  GPS_CHECK(!s.edit([](Graph& g) -> Why {
    g.add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
    g.add(Graph::Link{{"v", "src", -1}, {"k", "sink"}, "", {}});
    return std::nullopt;
  }));
  GPS_CHECK(s.modified() && s.graph().elements().size() == 2);
  GPS_CHECK(validated(s).report.complete && s.validation() &&
            s.graph().header().complete);
  GPS_CHECK(says(s.edit([](Graph& g) -> Why {
    g = Graph{};
    return "no";
  }),
                 "no"));
  GPS_CHECK(!s.edit(
      [](Graph&) -> Why { return std::nullopt; }));  // it changes nothing
  GPS_CHECK(s.graph().elements().size() == 2 && s.validation());

  std::puts("-- validate: what a source leads to; the rest is named");
  GPS_CHECK(!AddElement(s, "far", "fakesink"));
  GPS_CHECK(!s.validation() && !s.graph().header().complete);
  Validation v = validated(s);
  GPS_CHECK(v.left == std::vector<std::string>{"far"} && !v.report.complete &&
            played.elements.size() == 2);
  GPS_CHECK(std::get<Plan>(s.plan()).elements.size() ==
            3);  // run, saved and packaged: all of it
  GPS_CHECK(!AddElement(s, "gone", "not_installed"));
  validated(s);
  GPS_CHECK(played.find("gone"));  // so that validation says so
  engine::CancelToken cancelled;
  cancelled.cancel();
  GPS_CHECK(!AddElement(s, "far2", "fakesink"));
  s.validate(cancelled);
  GPS_CHECK(!s.validation());
  const int before = times;
  Session sinks(engine, {});
  GPS_CHECK(!AddElement(sinks, "k", "fakesink"));
  v = validated(sinks);
  GPS_CHECK(times == before &&
            contains(v.report.message, "no element is a source") &&
            v.left.size() == 1 && !v.report.complete);
  GPS_CHECK(validated(sinks).report.status == engine::Report::Status::kOk);

  std::puts("-- no plan");
  Session bad(engine, {"/nowhere"});
  GPS_CHECK(!bad.edit([](Graph& g) -> Why {
    g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  auto none = bad.validate(engine::CancelToken{});
  GPS_CHECK(std::holds_alternative<std::string>(none) &&
            contains(std::get<std::string>(none),
                     "template cam: not found in /nowhere"));

  std::puts("-- save");
  GPS_CHECK(says(s.save("", false), "name the file"));
  GPS_CHECK(says(s.save("a.conf", false), "a.conf is not a full path"));
  GPS_CHECK(!s.save(folder.path() + "/x/../a.conf", false));
  GPS_CHECK(s.path() == file && !s.modified() &&
            contains(os::ReadFile(file).value_or(""), "complete=0"));
  GPS_CHECK(!s.edit([](Graph& g) -> Why {
    auto& all = g.elements();
    all.erase(std::remove_if(
                  all.begin(), all.end(),
                  [](const auto& e) { return e.name != "v" && e.name != "k"; }),
              all.end());
    return std::nullopt;
  }));
  GPS_CHECK(validated(s).report.complete &&
            !s.save("", false));  // the file it is in
  GPS_CHECK(contains(os::ReadFile(file).value_or(""), "complete=1"));
  os::WriteFileAtomic(folder.path() + "/b.conf", "mine");
  GPS_CHECK(says(s.save(folder.path() + "/b.conf", false),
                 "there is a file at " + folder.path() + "/b.conf already"));
  GPS_CHECK(s.path() == file &&
            os::ReadFile(folder.path() + "/b.conf") == std::string("mine"));
  GPS_CHECK(!s.save(folder.path() + "/b.conf", true) &&
            s.path() == folder.path() + "/b.conf");
  GPS_CHECK(says(s.save("/proc/none/c.conf", false), "cannot write") &&
            s.path() == folder.path() + "/b.conf");

  std::puts("-- open");
  GPS_CHECK(!AddElement(s, "more", "fakesink"));
  GPS_CHECK(says(s.open(file), "changes that are not saved") &&
            s.graph().find("more"));
  GPS_CHECK(!s.edit([](Graph& g) -> Why {
    g = Graph{};
    return std::nullopt;
  }) && s.modified());
  os::WriteFileAtomic(folder.path() + "/broken.conf", "x\n");
  GPS_CHECK(says(s.open(folder.path() + "/broken.conf"),
                 "broken.conf: line 1: expected key=value"));
  GPS_CHECK(says(s.open(folder.path() + "/none.conf"), "cannot read") &&
            says(s.open("a.conf"), "not a full path"));
  GPS_CHECK(s.path() == folder.path() + "/b.conf" && s.modified());
  GPS_CHECK(!s.open(file));  // over an empty one
  GPS_CHECK(s.path() == file && !s.modified() &&
            s.graph().elements().size() == 2 && !s.validation() &&
            s.graph().header().complete);

  std::puts("-- templates: beside the file, then the library");
  const char* const k_template =
      "[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\n";
  const char* const k_user =
      "[gstpipestudio]\nversion=1\n\n[template:cam#1]\ntemplate=cam\n";
  os::WriteFileAtomic(folder.path() + "/u.conf", k_user);
  GPS_CHECK(!s.open(folder.path() + "/u.conf") &&
            std::holds_alternative<std::string>(s.plan()));
  os::WriteFileAtomic(folder.path() + "/templates/cam.conf", k_template);
  GPS_CHECK(std::holds_alternative<Plan>(s.plan()) &&
            std::get<Plan>(s.plan()).find("videotestsrc_0"));
  Session library(engine, {folder.path() + "/templates"});
  GPS_CHECK(!library.edit([](Graph& g) -> Why {
    g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  GPS_CHECK(std::holds_alternative<Plan>(library.plan()));  // not saved yet
  GPS_CHECK(library.TemplateFiles().size() == 1 &&
            library.TemplateFiles()[0].name == "cam");
  GPS_CHECK(!library.SaveTemplate("two", false) &&
            library.TemplateFiles().size() == 2 && library.modified());
  GPS_CHECK(says(library.SaveTemplate("two", false), "already") &&
            !library.SaveTemplate("two", true));
  GPS_CHECK(says(Session(engine, {}).SaveTemplate("x", false), "no library"));
  GPS_CHECK(!library.save(folder.path() + "/else/l.conf", false) &&
            os::exists(folder.path() + "/else/templates/cam.conf"));
  Session alone(engine, {});  // it runs from where it was saved
  GPS_CHECK(!alone.open(folder.path() + "/else/l.conf") &&
            std::holds_alternative<Plan>(alone.plan()));
  return testing::finish("session_test");
}
