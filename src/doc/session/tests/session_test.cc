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

#include "doc/projectfile/projectfile.h"
#include "doc/versions/versions.h"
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
using gps::testing::Contains;
using model::Graph;
using model::Plan;

namespace {

using Why = std::optional<std::string>;

Why AddElement(Session& s, const std::string& name,
               const std::string& factory) {
  return s.Edit([&](Graph& g) -> Why {
    g.Add(Graph::Element{name, factory, "", {}, {}, {}});
    return std::nullopt;
  });
}

// Adds an element with a name of the document's own.
Why Named(Session& s, const std::string& factory) {
  return s.Edit([&](Graph& g) -> Why {
    model::ElementNames names(g);
    g.Add(Graph::Element{names.Fresh(factory), factory, "", {}, {}, {}});
    model::Graph::Header header = g.header();
    header.next = names.next();
    g.SetHeader(header);
    return std::nullopt;
  });
}

Validation Validated(Session& s) {
  auto r = s.Validate(engine::CancelToken{});
  GPS_CHECK(std::holds_alternative<Validation>(r));
  return std::holds_alternative<Validation>(r) ? std::get<Validation>(r)
                                               : Validation{};
}

bool Says(const Why& why, const std::string& text) {
  if (why && !Contains(*why, text)) std::printf("   said: %s\n", why->c_str());
  return why && Contains(*why, text);
}

void Copy(gps::engine::Engine& engine, const std::string& file) {
  std::puts("-- a copy: the same in no file, not changed, saved elsewhere");
  Session copy(engine, {});
  GPS_CHECK(!copy.OpenCopy(file));
  GPS_CHECK(copy.path().empty() && !copy.modified() && !copy.FileText() &&
            copy.graph().elements().size() == 2);
  GPS_CHECK(copy.CheckDisk() == gps::doc::OnDisk::kSame);
  GPS_CHECK(
      Says(copy.OpenCopy(os::FolderOf(file) + "/none.conf"), "cannot read"));
}

void PlayedOnce(engine::Engine& engine) {
  std::puts("-- what was played and worked is not played again");
  Session u(engine, {});
  GPS_CHECK(!u.Edit([](Graph& g) -> Why {
    g.Add(Graph::Element{"v", "videotestsrc", "", {}, {}, {}});
    g.Add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
    g.Add(Graph::Link{{"v", "src", -1}, {"k", "sink"}, "", {}});
    return std::nullopt;
  }));
  const auto check = [&](bool fresh) {  // whether the engine was asked
    const auto one = std::get<doc::ValidationJob>(u.StartValidation(fresh));
    const auto kept =
        u.FinishValidation(one, doc::Play(engine, one, engine::CancelToken{}));
    GPS_CHECK(kept && kept->report.status == engine::Report::Status::kOk);
    return !one.known;
  };
  GPS_CHECK(check(false) && !check(false));
  GPS_CHECK(!AddElement(u, "aside", "fakesink"));  // nothing leads to it
  GPS_CHECK(!check(false) && !u.validation()->report.complete &&
            u.validation()->left.size() == 1);
  u.Undo();
  GPS_CHECK(!check(false) && u.validation()->report.complete);
  const auto set = [&](const char* value) {
    GPS_CHECK(!u.Edit([&](Graph& g) -> Why {
      g.elements()[0].props = {{"pattern", value}};
      return std::nullopt;
    }));
  };
  set("ball");
  GPS_CHECK(check(false));  // another pipeline
  u.Undo();
  GPS_CHECK(!check(false));
  GPS_CHECK(check(true) && !check(false));
  u.Redo();
  GPS_CHECK(check(false));  // a fresh one forgets the others
}

}  // namespace

int main() {
  os::TempFolder folder("gps-session");
  const std::string file = folder.path() + "/a.conf";
  testing::FakeEngine engine;
  engine.Knows("videotestsrc", "<src");
  engine.Knows("fakesink", "sink");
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
  GPS_CHECK(!s.Edit([](Graph& g) -> Why {
    g.Add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
    g.Add(Graph::Link{{"v", "src", -1}, {"k", "sink"}, "", {}});
    return std::nullopt;
  }));
  GPS_CHECK(s.modified() && s.graph().elements().size() == 2);
  GPS_CHECK(Validated(s).report.complete && s.validation() &&
            s.graph().header().complete);
  GPS_CHECK(Says(s.Edit([](Graph& g) -> Why {
    g = Graph{};
    return "no";
  }),
                 "no"));
  GPS_CHECK(!s.Edit(
      [](Graph&) -> Why { return std::nullopt; }));  // it changes nothing
  GPS_CHECK(s.graph().elements().size() == 2 && s.validation());

  std::puts("-- validate: what a source leads to; the rest is named");
  GPS_CHECK(!AddElement(s, "far", "fakesink"));
  GPS_CHECK(!s.validation() && !s.graph().header().complete);
  Validation v = Validated(s);
  GPS_CHECK(v.left == std::vector<std::string>{"far"} && !v.report.complete &&
            played.elements.size() == 2);
  GPS_CHECK(std::get<Plan>(s.Plan()).elements.size() ==
            3);  // run, saved and packaged: all of it
  GPS_CHECK(!AddElement(s, "gone", "not_installed"));
  Validated(s);
  GPS_CHECK(played.Find("gone"));  // so that validation says so
  engine::CancelToken cancelled;
  cancelled.Cancel();
  GPS_CHECK(!AddElement(s, "far2", "fakesink"));
  s.Validate(cancelled);
  GPS_CHECK(!s.validation());
  const int before = times;
  Session sinks(engine, {});
  GPS_CHECK(Contains(Validated(sinks).report.message, "add an element") &&
            times == before);
  GPS_CHECK(!AddElement(sinks, "k", "fakesink"));
  // No source at all: the engine looks at the whole, as at a part.
  v = Validated(sinks);
  GPS_CHECK(times == before + 1 && played.Find("k") && v.left.empty());

  std::puts("-- no plan");
  Session bad(engine, {"/nowhere"});
  GPS_CHECK(!bad.Edit([](Graph& g) -> Why {
    g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  auto none = bad.Validate(engine::CancelToken{});
  GPS_CHECK(std::holds_alternative<std::string>(none) &&
            Contains(std::get<std::string>(none),
                     "template cam: not found in /nowhere"));

  std::puts("-- save");
  GPS_CHECK(Says(s.Save("", false), "name the file"));
  GPS_CHECK(Says(s.Save("a.conf", false), "a.conf is not a full path"));
  GPS_CHECK(!s.Save(folder.path() + "/x/../a.conf", false));
  GPS_CHECK(s.path() == file && !s.modified() &&
            Contains(os::ReadFile(file).value_or(""), "complete=0"));
  GPS_CHECK(!s.Edit([](Graph& g) -> Why {
    auto& all = g.elements();
    all.erase(std::remove_if(
                  all.begin(), all.end(),
                  [](const auto& e) { return e.name != "v" && e.name != "k"; }),
              all.end());
    return std::nullopt;
  }));
  GPS_CHECK(Validated(s).report.complete &&
            !s.Save("", false));  // the file it is in
  GPS_CHECK(Contains(os::ReadFile(file).value_or(""), "complete=1"));
  os::WriteFileAtomic(folder.path() + "/b.conf", "mine");
  GPS_CHECK(Says(s.Save(folder.path() + "/b.conf", false),
                 "there is a file at " + folder.path() + "/b.conf already"));
  GPS_CHECK(s.path() == file &&
            os::ReadFile(folder.path() + "/b.conf") == std::string("mine"));
  GPS_CHECK(!s.Save(folder.path() + "/b.conf", true) &&
            s.path() == folder.path() + "/b.conf");
  GPS_CHECK(Says(s.Save("/proc/none/c.conf", false), "cannot write") &&
            s.path() == folder.path() + "/b.conf");

  std::puts("-- open");
  GPS_CHECK(!AddElement(s, "more", "fakesink"));
  GPS_CHECK(Says(s.Open(file), "changes that are not saved") &&
            s.graph().Find("more"));
  GPS_CHECK(!s.Edit([](Graph& g) -> Why {
    g = Graph{};
    return std::nullopt;
  }) && s.modified());
  os::WriteFileAtomic(folder.path() + "/broken.conf", "x\n");
  GPS_CHECK(Says(s.Open(folder.path() + "/broken.conf"),
                 "broken.conf: line 1: expected key=value"));
  GPS_CHECK(Says(s.Open(folder.path() + "/none.conf"), "cannot read") &&
            Says(s.Open("a.conf"), "not a full path"));
  GPS_CHECK(s.path() == folder.path() + "/b.conf" && s.modified());
  GPS_CHECK(!s.Open(file));  // over an empty one
  GPS_CHECK(s.path() == file && !s.modified() &&
            s.graph().elements().size() == 2 && !s.validation() &&
            s.graph().header().complete);

  Copy(engine, file);

  std::puts("-- only a .conf is saved over");
  const std::string other = folder.path() + "/.bashrc";
  os::WriteFileAtomic(other, "mine");
  GPS_CHECK(Says(s.Save(other, true), "ends with .conf") &&
            *os::ReadFile(other) == "mine");

  std::puts("-- restore: a backup's text, modified until saved");
  {
    Session r(engine, {});
    const std::string text = *os::ReadFile(file);
    GPS_CHECK(Says(r.Restore(file, "x\n"), "line 1: expected key=value"));
    GPS_CHECK(!r.Restore(file, text) && r.path() == file && r.modified() &&
              r.graph().elements().size() == 2 && !r.CanUndo());
    GPS_CHECK(!AddElement(r, "more", "fakesink"));
    GPS_CHECK(Says(r.Restore("", text), "changes that are not saved"));
    r.Undo();
    GPS_CHECK(r.modified());  // still not what the file holds
    GPS_CHECK(!r.Save("", false) && !r.modified());
    // The file changed while the program was closed: seen, not written over.
    Session w(engine, {});
    GPS_CHECK(!w.Restore(file, text, "as it was"));
    GPS_CHECK(!AddElement(w, "more", "fakesink"));
    GPS_CHECK(w.CheckDisk() == gps::doc::OnDisk::kChanged);
    GPS_CHECK(Says(w.Save("", false), "another program changed"));
    Session u(engine, {});
    GPS_CHECK(!u.Restore("", text) && u.path().empty() && u.modified());
  }

  std::puts("-- a save keeps what it went over; back to it, as a change");
  {
    const std::string yard = folder.path() + "/yard";
    const std::string list = folder.path() + "/projects";
    const std::string conf = gps::doc::NewProject(yard, "").conf;
    Session v(engine, {}, list);
    GPS_CHECK(!v.Open(conf));
    const auto add = [&v](const std::string& name) {
      return v.Edit([&](gps::model::Graph& g) -> std::optional<std::string> {
        g.Add(gps::model::Graph::Element{name, "queue", "", {}, {}, {}});
        return std::nullopt;
      });
    };
    GPS_CHECK(!add("one") && !v.Save("", false) && !add("two") &&
              !v.Save("", false));
    GPS_CHECK(gps::doc::Projects(list).size() == 1);  // its project is told
    const auto versions = gps::doc::Versions(conf);
    GPS_CHECK_EQ(versions.size(), 2U);
    GPS_CHECK(!v.BackTo(versions.front().path) && v.modified() &&
              v.graph().elements().size() == 1);
    v.Undo();
    GPS_CHECK(!v.modified() && v.graph().elements().size() == 2);
    GPS_CHECK(Says(v.BackTo(yard + "/none"), "cannot read"));
  }

  std::puts("-- the file changed by another program");
  {
    using gps::doc::OnDisk;
    const std::string file = folder.path() + "/shared.conf";
    const std::string head = "[gstpipestudio]\nversion=1\n";
    const auto with = [&](const std::string& name) {
      return head + "\n[element:" + name + "]\nfactory=queue\n";
    };
    const auto write = [&](const std::string& text) {
      GPS_CHECK(!os::WriteFileAtomic(file, text));
    };
    write(with("one"));
    Session d(engine, {});
    Session other(engine, {});
    GPS_CHECK(!d.Open(file) && !other.Open(file));
    const auto name = [&d] { return d.graph().elements()[0].name; };
    const auto rename = [](Session& in, const std::string& to) {
      GPS_CHECK(!in.Edit([&](gps::model::Graph& g) -> Why {
        g.elements()[0].name = to;
        return std::nullopt;
      }));
    };
    GPS_CHECK(d.CheckDisk() == OnDisk::kSame);

    rename(other, "two");
    GPS_CHECK(!other.Save("", false));
    GPS_CHECK(d.ChangedOnDisk() && d.CheckDisk() == OnDisk::kTaken);
    GPS_CHECK(name() == "two" && !d.modified() && !d.ChangedOnDisk());
    d.Undo();  // nothing is lost by it
    GPS_CHECK(name() == "one" && d.modified());

    write(with("three"));  // and changes of its own: it is asked about
    GPS_CHECK(d.CheckDisk() == OnDisk::kChanged && name() == "one");
    GPS_CHECK(Says(d.Save("", false), "another program changed"));
    GPS_CHECK(*os::ReadFile(file) == with("three"));
    d.KeepMine();
    GPS_CHECK(d.CheckDisk() == OnDisk::kSame && d.modified());
    GPS_CHECK(!d.Save("", false) && !d.modified());

    rename(d, "four");
    write(with("five"));
    GPS_CHECK(d.CheckDisk() == OnDisk::kChanged && !d.TakeFile());
    GPS_CHECK(name() == "five" && !d.modified());

    write("no conf");
    GPS_CHECK(d.CheckDisk() == OnDisk::kBroken && name() == "five" &&
              d.TakeFile() && name() == "five");
    rename(d, "six");
    write("\n" + with("six"));  // the same, written another way
    GPS_CHECK(d.CheckDisk() == OnDisk::kSame && !d.modified());

    os::Remove(file);
    GPS_CHECK(d.CheckDisk() == OnDisk::kGone && d.modified() &&
              d.CheckDisk() == OnDisk::kSame);
    GPS_CHECK(!d.Save("", false) && os::Exists(file));
  }

  std::puts("-- templates: beside the file, then the library");
  const char* const k_template =
      "[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\n";
  const char* const k_user =
      "[gstpipestudio]\nversion=1\n\n[template:cam#1]\ntemplate=cam\n";
  os::WriteFileAtomic(folder.path() + "/u.conf", k_user);
  GPS_CHECK(!s.Open(folder.path() + "/u.conf") &&
            std::holds_alternative<std::string>(s.Plan()));
  os::WriteFileAtomic(folder.path() + "/templates/cam.conf", k_template);
  GPS_CHECK(std::holds_alternative<Plan>(s.Plan()) &&
            std::get<Plan>(s.Plan()).Find("videotestsrc_0"));
  GPS_CHECK(s.Owners().size() == 1 &&
            s.Owners().at("videotestsrc_0") == "cam#1");
  Session library(engine, {folder.path() + "/templates"});
  GPS_CHECK(!library.Edit([](Graph& g) -> Why {
    g.Add(Graph::Template{"cam#1", {{"template", "cam"}}});
    return std::nullopt;
  }));
  GPS_CHECK(std::holds_alternative<Plan>(library.Plan()));  // not saved yet
  GPS_CHECK(library.TemplateFiles().size() == 1 &&
            library.TemplateFiles()[0].name == "cam");
  GPS_CHECK(!library.SaveTemplate("two", false) &&
            library.TemplateFiles().size() == 2 && library.modified());
  GPS_CHECK(Says(library.SaveTemplate("two", false), "already") &&
            !library.SaveTemplate("two", true));
  GPS_CHECK(Says(Session(engine, {}).SaveTemplate("x", false), "no library"));
  GPS_CHECK(!library.Save(folder.path() + "/else/l.conf", false) &&
            os::Exists(folder.path() + "/else/templates/cam.conf"));
  Session alone(engine, {});  // it runs from where it was saved
  GPS_CHECK(!alone.Open(folder.path() + "/else/l.conf") &&
            std::holds_alternative<Plan>(alone.Plan()));

  std::puts(
      "-- undo, redo: a change too; back where the file is: not modified");
  Session u(engine, {});
  GPS_CHECK(!u.CanUndo() && !u.CanRedo());
  GPS_CHECK(!Named(u, "fakesink") && !Named(u, "videotestsrc"));
  GPS_CHECK(u.graph().elements().size() == 2 && u.CanUndo());
  GPS_CHECK(!u.Save(folder.path() + "/u2.conf", false) && !u.modified());
  u.Undo();
  GPS_CHECK(u.graph().elements().size() == 1 && u.modified() && u.CanRedo());
  u.Redo();
  GPS_CHECK(u.graph().elements().size() == 2 && !u.modified());
  u.Redo();  // nothing to redo
  GPS_CHECK(u.graph().elements().size() == 2);

  std::puts("-- an undone name never returns");
  u.Undo();
  GPS_CHECK(!Named(u, "fakesink"));
  GPS_CHECK(u.graph().Find("fakesink_2") && !u.graph().Find("fakesink_1") &&
            !u.CanRedo());

  std::puts("-- complete: of the validation, never of an old step");
  GPS_CHECK(!u.Edit([](Graph& g) -> Why {
    Graph played;
    played.SetHeader(g.header());
    played.Add(Graph::Element{"v", "videotestsrc", "", {}, {}, {}});
    played.Add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
    played.Add(Graph::Link{{"v", "src", -1}, {"k", "sink"}, "", {}});
    g = played;
    return std::nullopt;
  }));
  GPS_CHECK(Validated(u).report.complete && u.graph().header().complete);
  GPS_CHECK(!u.Save("", false) &&
            Contains(os::ReadFile(u.path()).value_or(""), "complete=1"));
  u.Undo();
  GPS_CHECK(!u.validation() && !u.graph().header().complete);
  GPS_CHECK(!u.Save("", false) &&
            Contains(os::ReadFile(u.path()).value_or(""), "complete=0"));
  u.Redo();  // the state the file had before: no validation says so now
  GPS_CHECK(!u.graph().header().complete);

  std::puts("-- two halves: a validation of a state that is gone is not kept");
  auto started = u.StartValidation();
  GPS_CHECK(std::holds_alternative<doc::ValidationJob>(started));
  const auto job = std::get<doc::ValidationJob>(started);
  GPS_CHECK(!AddElement(u, "late", "fakesink"));
  GPS_CHECK(
      !u.FinishValidation(job, doc::Play(engine, job, engine::CancelToken{})) &&
      !u.validation());
  u.Undo();  // back at the state it is of
  GPS_CHECK(
      u.FinishValidation(job, doc::Play(engine, job, engine::CancelToken{})) &&
      u.validation() && u.graph().header().complete);
  GPS_CHECK(std::get<Plan>(u.PlayedPlan()).elements.size() == 2);

  std::puts("-- new: no file, no history, no validation");
  u.New();
  GPS_CHECK(u.path().empty() && !u.modified() && !u.validation() &&
            !u.CanUndo() && u.graph().elements().empty());
  GPS_CHECK(
      !u.FinishValidation(job, doc::Play(engine, job, engine::CancelToken{})));
  PlayedOnce(engine);
  return testing::Finish("session_test");
}
