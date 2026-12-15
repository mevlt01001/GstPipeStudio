// session_test.cc – a document's life: edit, validate, save, open.
// SPDX-License-Identifier: MIT
#include "doc/session/session.h"

#include <stdlib.h>
#include <sys/stat.h>

#include <algorithm>

#include "engine/api/tests/fake.h"
#include "os/files/files.h"
#include "testing/check.h"

using namespace gps;
using doc::Session;
using doc::Validation;
using gps::testing::contains;
using model::Graph;
using model::Plan;

namespace {

using Why = std::optional<std::string>;

Why addElement(Session& s, const std::string& name,
               const std::string& factory) {
  return s.edit([&](Graph& g) -> Why {
    g.add(Graph::Element{name, factory, "", {}, {}, {}});
    return std::nullopt;
  });
}

Validation validated(Session& s) {
  auto r = s.validate(engine::CancelToken{});
  CHECK(std::holds_alternative<Validation>(r));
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
  engine.onValidate = [&](const Plan& plan, const engine::CancelToken&) {
    played = plan;
    ++times;
    engine::Report r;
    r.complete = true;
    return r;
  };
  Session s(engine, {folder.path() + "/library"});

  std::puts("-- edit: all or nothing; a change takes the last validation away");
  CHECK(s.path().empty() && !s.modified() && !s.validation());
  CHECK(!addElement(s, "v", "videotestsrc"));
  CHECK(!s.edit([](Graph& g) -> Why {
    g.add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
    g.add(Graph::Link{{"v", "src", -1}, {"k", "sink"}, "", {}});
    return std::nullopt;
  }));
  CHECK(s.modified() && s.graph().elements().size() == 2);
  CHECK(validated(s).report.complete && s.validation() &&
        s.graph().header().complete);
  CHECK(says(s.edit([](Graph& g) -> Why {
    g = Graph{};
    return "no";
  }),
             "no"));
  CHECK(!s.edit(
      [](Graph&) -> Why { return std::nullopt; }));  // it changes nothing
  CHECK(s.graph().elements().size() == 2 && s.validation());

  std::puts("-- validate: what a source leads to; the rest is named");
  CHECK(!addElement(s, "far", "fakesink"));
  CHECK(!s.validation() && !s.graph().header().complete);
  Validation v = validated(s);
  CHECK(v.left == std::vector<std::string>{"far"} && !v.report.complete &&
        played.elements.size() == 2);
  CHECK(std::get<Plan>(s.plan()).elements.size() ==
        3);  // run, saved and packaged: all of it
  CHECK(!addElement(s, "gone", "not_installed"));
  validated(s);
  CHECK(played.find("gone"));  // so that validation says so
  engine::CancelToken cancelled;
  cancelled.cancel();
  CHECK(!addElement(s, "far2", "fakesink"));
  s.validate(cancelled);
  CHECK(!s.validation());
  const int before = times;
  Session sinks(engine, {});
  CHECK(!addElement(sinks, "k", "fakesink"));
  v = validated(sinks);
  CHECK(times == before &&
        contains(v.report.message, "no element is a source") &&
        v.left.size() == 1 && !v.report.complete);
  CHECK(validated(sinks).report.status == engine::Report::Status::Ok);

  std::puts("-- no plan");
  Session bad(engine, {"/nowhere"});
  CHECK(!bad.edit([](Graph& g) -> Why {
    g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  auto none = bad.validate(engine::CancelToken{});
  CHECK(std::holds_alternative<std::string>(none) &&
        contains(std::get<std::string>(none),
                 "template cam: not found in /nowhere"));

  std::puts("-- save");
  CHECK(says(s.save("", false), "name the file"));
  CHECK(says(s.save("a.conf", false), "a.conf is not a full path"));
  CHECK(!s.save(folder.path() + "/x/../a.conf", false));
  CHECK(s.path() == file && !s.modified() &&
        contains(os::readFile(file).value_or(""), "complete=0"));
  CHECK(!s.edit([](Graph& g) -> Why {
    auto& all = g.elements();
    all.erase(std::remove_if(
                  all.begin(), all.end(),
                  [](const auto& e) { return e.name != "v" && e.name != "k"; }),
              all.end());
    return std::nullopt;
  }));
  CHECK(validated(s).report.complete &&
        !s.save("", false));  // the file it is in
  CHECK(contains(os::readFile(file).value_or(""), "complete=1"));
  os::writeFileAtomic(folder.path() + "/b.conf", "mine");
  CHECK(says(s.save(folder.path() + "/b.conf", false),
             "there is a file at " + folder.path() + "/b.conf already"));
  CHECK(s.path() == file &&
        os::readFile(folder.path() + "/b.conf") == std::string("mine"));
  CHECK(!s.save(folder.path() + "/b.conf", true) &&
        s.path() == folder.path() + "/b.conf");
  CHECK(says(s.save("/proc/none/c.conf", false), "cannot write") &&
        s.path() == folder.path() + "/b.conf");

  std::puts("-- open");
  CHECK(!addElement(s, "more", "fakesink"));
  CHECK(says(s.open(file), "changes that are not saved") &&
        s.graph().find("more"));
  CHECK(!s.edit([](Graph& g) -> Why {
    g = Graph{};
    return std::nullopt;
  }) && s.modified());
  os::writeFileAtomic(folder.path() + "/broken.conf", "x\n");
  CHECK(says(s.open(folder.path() + "/broken.conf"),
             "broken.conf: line 1: expected key=value"));
  CHECK(says(s.open(folder.path() + "/none.conf"), "cannot read") &&
        says(s.open("a.conf"), "not a full path"));
  CHECK(s.path() == folder.path() + "/b.conf" && s.modified());
  CHECK(!s.open(file));  // over an empty one
  CHECK(s.path() == file && !s.modified() && s.graph().elements().size() == 2 &&
        !s.validation() && s.graph().header().complete);

  std::puts("-- templates: beside the file, then the library");
  const char* const kTemplate =
      "[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\n";
  const char* const kUser =
      "[gstpipestudio]\nversion=1\n\n[template:cam#1]\ntemplate=cam\n";
  os::writeFileAtomic(folder.path() + "/u.conf", kUser);
  CHECK(!s.open(folder.path() + "/u.conf") &&
        std::holds_alternative<std::string>(s.plan()));
  os::writeFileAtomic(folder.path() + "/templates/cam.conf", kTemplate);
  CHECK(std::holds_alternative<Plan>(s.plan()) &&
        std::get<Plan>(s.plan()).find("videotestsrc_0"));
  Session library(engine, {folder.path() + "/templates"});
  CHECK(!library.edit([](Graph& g) -> Why {
    g.add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  CHECK(std::holds_alternative<Plan>(library.plan()));  // not saved yet
  CHECK(library.templateFiles().size() == 1 &&
        library.templateFiles()[0].name == "cam");
  CHECK(!library.saveTemplate("two", false) &&
        library.templateFiles().size() == 2 && library.modified());
  CHECK(says(library.saveTemplate("two", false), "already") &&
        !library.saveTemplate("two", true));
  CHECK(says(Session(engine, {}).saveTemplate("x", false), "no library"));
  CHECK(!library.save(folder.path() + "/else/l.conf", false) &&
        os::exists(folder.path() + "/else/templates/cam.conf"));
  Session alone(engine, {});  // it runs from where it was saved
  CHECK(!alone.open(folder.path() + "/else/l.conf") &&
        std::holds_alternative<Plan>(alone.plan()));
  return testing::finish("session_test");
}
