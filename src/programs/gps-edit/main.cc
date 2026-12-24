// main.cc – gps-edit: a pipeline document made, changed and shown from the
// command line, with the same edit operations as the MCP's edit_pipeline.
// One JSON line on stdout (launch, and picture without a file: the thing
// itself; examples: words for a person); logs on stderr. Exit: 0 done, 1 not
// done (the file is as it was, but for what fix could mend), 2 usage or
// GStreamer cannot start. Each call opens the file, does one thing and writes
// it: the file is the state. It reads arguments, wires the modules and turns
// their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/backups/backups.h"
#include "doc/conffile/conffile.h"
#include "doc/diagram/diagram.h"
#include "doc/editops/editops.h"
#include "doc/editrules/editrules.h"
#include "doc/examples/examples.h"
#include "doc/launchsyntax/launchsyntax.h"
#include "doc/library/library.h"
#include "doc/mending/mending.h"
#include "doc/picture/picture.h"
#include "doc/privacy/privacy.h"
#include "doc/problems/problems.h"
#include "doc/session/session.h"
#include "doc/sharelink/sharelink.h"
#include "doc/templates/templates.h"
#include "doc/timeline/timeline.h"
#include "doc/versions/versions.h"
#include "doc/view/view.h"
#include "engine/api/api.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "json/json.h"
#include "layoutengine/layoutengine.h"
#include "model/capswords/capswords.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "routing/routing.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace os = gps::os;
namespace wire = gps::wire;

// A command: what follows its name, how many of them there are, and what it
// does.
struct Command {
  const char* group;
  const char* name;
  const char* arguments;
  std::size_t fewest, most;
  const char* does;
};

constexpr std::size_t kAny = std::numeric_limits<std::size_t>::max();
constexpr std::size_t kDoesAt = 42;  // the column of what a command does

constexpr const char* kLook = "Look";
constexpr const char* kChange = "Change";
constexpr const char* kKeep = "Keep: what went before, and what was not saved";
constexpr const char* kShare = "Share";
constexpr const char* kTemplates =
    "Templates: pipelines used as one box in others";

constexpr std::array kCommands{
    Command{kLook, "show", "<pipeline.conf>", 1, 1, "All that is in it"},
    Command{kLook, "view", "<pipeline.conf>", 1, 1, "The boxes and their pads"},
    Command{kLook, "box", "<pipeline.conf> <box>", 2, 2, "What one box shows"},
    Command{kLook, "link", "<pipeline.conf> <element> <pad>", 3, 3,
            "What the link from a src pad shows"},
    Command{kLook, "flows", "<pipeline.conf>", 1, 1,
            "Checks it: what each link carries"},
    Command{kLook, "after", "<pipeline.conf> <element> <pad>", 3, 3,
            "The elements that can come next"},
    Command{kLook, "layout", "<pipeline.conf> [<sizes | ->] [--width <pixels>]",
            1, 4, "Where the boxes and the links go"},
    Command{kChange, "new", "<pipeline.conf>", 1, 1, "An empty one"},
    Command{kChange, "edit", "<pipeline.conf> <operations | ->", 2, 2,
            "A JSON list of them, - from stdin"},
    Command{kChange, "fix", "<pipeline.conf>", 1, 1,
            "Checks it, puts in what its links lack"},
    Command{kChange, "operations", "", 0, 0, "What an edit can do, its fields"},
    Command{kChange, "examples", "", 0, 0,
            "The pipelines that come with it: copy one"},
    Command{kKeep, "versions", "<pipeline.conf>", 1, 1,
            "What earlier saves went over"},
    Command{kKeep, "restore", "<pipeline.conf> <saved>", 2, 2,
            "Back to one of them"},
    Command{kKeep, "backups", "", 0, 0, "What the window did not save"},
    Command{kKeep, "recover", "<backup id> <pipeline.conf>", 2, 2,
            "One of them, into a file"},
    Command{kKeep, "discard", "<backup id>", 1, 1, "One of them goes"},
    Command{kShare, "picture", "<pipeline.conf> [<file.svg>]", 1, 2,
            "A drawing (--light, --dark: only that)"},
    Command{kShare, "launch", "<pipeline.conf>", 1, 1,
            "The gst-launch-1.0 command that plays it"},
    Command{kShare, "share", "<pipeline.conf>", 1, 1,
            "A link that shows it in a browser"},
    Command{kShare, "part", "<pipeline.conf> <box>...", 2, kAny,
            "Some of it, to add to another"},
    Command{kTemplates, "templates", "", 0, 0, "Those there are"},
    Command{kTemplates, "template-rename", "<name> <new name>", 2, 2,
            "Gives one another name"},
    Command{kTemplates, "template-remove", "<name>", 1, 1,
            "Moves one to the trash"},
    Command{kTemplates, "template-export", "<name> <file.conf>", 2, 2,
            "Copies one into a file"},
    Command{kTemplates, "template-import", "<file.conf> [<name>]", 1, 2,
            "Makes one of a file"},
};

// "picture <pipeline.conf> [<file.svg>]"
std::string Typed(const Command& c) {
  return std::string(c.name) + (*c.arguments ? " " : "") + c.arguments;
}

std::string Help() {
  std::string text =
      "Usage: gps-edit <command> ...\n\n"
      "Makes, changes and shows a pipeline's file, one step at a time.\n";
  const char* group = nullptr;
  for (const Command& c : kCommands) {
    if (c.group != group) text += "\n" + std::string(c.group) + "\n";
    group = c.group;
    std::string line = "  " + Typed(c);
    if (line.size() + 2 > kDoesAt) {
      text += line + "\n";
      line.clear();
    }
    line.resize(kDoesAt, ' ');
    text += line + c.does + "\n";
  }
  return text + R"(
Example
  gps-edit new cam.conf
  gps-edit edit cam.conf '[{"op":"add_element","factory":"videotestsrc","id":"s"},
                          {"op":"add_after","element":"s","factory":"autovideosink"}]'
  gps-edit picture cam.conf cam.svg
An id is a name for that one command; "created" in the answer has the names in
the file: videotestsrc_0, autovideosink_1.

The answer is one line of JSON on stdout, or the drawing itself when no file is
given for it; what happens meanwhile is on stderr. In a terminal the examples
are listed in words, unless --json is given.
Exit: 0 done, 1 not done and the file is as it was, 2 wrong arguments. fix
keeps what helped, and ends with 1 when something is still wrong.
)";
}

int Usage(os::JsonOut& out, const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  out.Line(wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

int Failed(os::JsonOut& out, const std::string& message) {
  gps::json::Writer w;
  out.Line(w.BeginObject()
               .Key("ok")
               .Boolean(false)
               .Key("error")
               .String(message)
               .End()
               .str());
  return 1;
}

// {"ok":true,"path":..,"modified":..,"graph":..}, before more keys.
void Document(gps::json::Writer& w, const doc::Session& session) {
  w.BeginObject()
      .Key("ok")
      .Boolean(true)
      .Key("path")
      .String(session.path())
      .Key("modified")
      .Boolean(session.modified())
      .Key("graph")
      .Raw(wire::ToJson(session.graph()));
}

// Why an edit was not done; the names there are, when it asked for another.
std::string Refusal(const std::string& why, const gps::model::Graph& graph) {
  if (why.find("there is no element named ") == std::string::npos) return why;
  std::string names;
  for (const auto& e : graph.elements()) names += ", " + e.name;
  for (const auto& t : graph.templates()) names += ", " + t.id;
  return why + (names.empty() ? ". The file has none yet"
                              : ". The file has these: " + names.substr(2));
}

// "takenOut": what was private in what leaves the computer.
void TakenOut(gps::json::Writer& w, const std::vector<std::string>& what) {
  w.Key("takenOut").BeginArray();
  for (const std::string& t : what) w.String(t);
  w.End();
}

int Versions(os::JsonOut& out, const std::string& file) {
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("versions").BeginArray();
  for (const doc::Moment& m : doc::Timeline(file)) {
    w.BeginObject()
        .Key("saved")
        .String(m.version.saved)
        .Key("path")
        .String(m.version.path)
        .Key("then")
        .String(m.then)
        .End();
  }
  out.Line(w.End().End().str());
  return 0;
}

int Backups(os::JsonOut& out, const doc::Backups& backups) {
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("backups").BeginArray();
  for (const doc::Backup& b : backups.List()) {
    w.BeginObject().Key("id").String(b.id).Key("path").String(b.path);
    w.Key("inUse").Boolean(b.in_use).End();
  }
  out.Line(w.End().End().str());
  return 0;
}

int Templates(os::JsonOut& out, const os::Places& places) {
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("templates").BeginArray();
  for (const doc::TemplateFile& t :
       doc::TemplateFiles("", places.TemplateLibraries())) {
    w.BeginObject().Key("name").String(t.name).Key("path").String(t.path).End();
  }
  out.Line(w.End().End().str());
  return 0;
}

// What the library's template commands did: the templates as they are now.
int Library(os::JsonOut& out, const os::Places& places,
            const std::optional<std::string>& not_done) {
  return not_done ? Failed(out, *not_done) : Templates(out, places);
}

std::string Input(const std::string& given) {
  return given == "-" ? std::string(std::istreambuf_iterator<char>(std::cin),
                                    std::istreambuf_iterator<char>())
                      : given;
}

void Values(gps::json::Writer& w, const doc::Values& values) {
  w.Key("values").BeginObject();
  for (const auto& [key, value] : values) w.Key(key).String(value);
  w.End();
}

// What each link carries once the pipeline is checked.
int Flows(os::JsonOut& out, doc::Session& session) {
  const gps::engine::CancelToken never;
  const auto checked = session.Validate(never);
  if (const auto* why = std::get_if<std::string>(&checked)) {
    return Failed(out, *why);
  }
  const auto& report = std::get<doc::Validation>(checked).report;
  const auto flows = doc::FlowsOf(session);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("path").String(session.path());
  w.Key("complete").Boolean(report.complete);
  w.Key("message").String(report.message).Key("links").BeginArray();
  for (const auto& l : session.graph().links()) {
    const auto it = flows.find(l.src);
    const std::string caps = it == flows.end() ? "" : it->second;
    w.BeginObject().Key("src").String(l.src.element);
    w.Key("srcPad").String(gps::model::PadText(l.src));
    w.Key("sink").String(l.sink.element).Key("sinkPad").String(l.sink.name);
    w.Key("caps").String(caps).Key("words").BeginArray();
    for (const std::string& line : gps::model::WordsOf(caps).brief) {
      w.String(line);
    }
    w.End().End();
  }
  w.End();
  out.Line(w.End().str());
  return 0;
}

// What could be mended is saved, also when something is still wrong then.
int Fix(os::JsonOut& out, doc::Session& session, gps::engine::Engine& engine) {
  const gps::engine::CancelToken never;
  doc::Library library(engine);
  const auto done = doc::Mend(session, library, never);
  if (const auto* why = std::get_if<std::string>(&done)) {
    return Failed(out, *why);
  }
  const auto& [made, left] = std::get<doc::Mended>(done);
  if (!made.empty()) {
    if (auto bad = session.Save("", false)) return Failed(out, *bad);
  }
  const auto wrong = std::ranges::find_if(left, &doc::Problem::is_error);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(wrong == left.end());
  if (wrong != left.end()) w.Key("error").String(wrong->Line());
  w.Key("path").String(session.path()).Key("made").BeginArray();
  for (const std::string& m : made) w.String(m);
  w.End().Key("left").BeginArray();
  for (const doc::Problem& p : left) {
    w.BeginObject().Key("element").String(p.element).Key("text").String(p.text);
    w.Key("isError").Boolean(p.is_error).Key("command").String(p.command).End();
  }
  w.End();
  out.Line(w.End().str());
  return wrong == left.end() ? 0 : 1;
}

// view, box, link, after and part: what the document shows, on an open session.
int Viewed(os::JsonOut& out, const std::vector<std::string>& args,
           const doc::Session& session, gps::engine::Engine& engine) {
  doc::Library library(engine);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("path").String(session.path());
  if (args[0] == "view") {
    w.Key("boxes").BeginArray();
    for (const doc::DiagramBox& b :
         doc::BoxesOf(session.graph(), doc::PadsOf(session, library))) {
      w.BeginObject().Key("id").String(b.id).Key("pads").BeginArray();
      for (const auto& pad : b.pads) w.Raw(gps::wire::ToJson(pad));
      w.End().End();
    }
    w.End();
  } else if (args[0] == "box") {
    const doc::Shown shown = doc::BoxShows(session, library, args[2]);
    if (const auto* e = std::get_if<doc::ElementView>(&shown)) {
      w.Key("kind").String("element").Key("name").String(e->name);
      w.Key("factory").Raw(gps::wire::ToJson(e->info));
      Values(w, e->values);
    } else if (const auto* u = std::get_if<doc::UnknownView>(&shown)) {
      w.Key("kind").String("not installed").Key("name").String(u->name);
      w.Key("factory_name").String(u->factory);
      Values(w, u->values);
    } else if (const auto* r = std::get_if<doc::ReferenceView>(&shown)) {
      w.Key("kind").String("reference").Key("id").String(r->id);
      w.Key("template").String(r->template_name).Key("parameters").BeginArray();
      for (const std::string& p : r->parameters) w.String(p);
      w.End();
      Values(w, r->values);
    } else {
      return Failed(out, "no box " + args[2]);
    }
  } else if (args[0] == "link") {
    const auto key = gps::model::SrcFromText(args[2], args[3]);
    const doc::Shown shown =
        key ? doc::LinkShows(session, library, *key) : doc::Shown{};
    const auto* l = std::get_if<doc::LinkView>(&shown);
    if (!l) return Failed(out, "no link from " + args[2] + "." + args[3]);
    w.Key("kind").String("link").Key("title").String(l->title);
    w.Key("caps").String(l->caps).Key("sink_pad").BeginArray();
    for (const auto& p : l->sink_pad) w.Raw(gps::wire::ToJson(p));
    w.End();
    Values(w, l->values);
  } else if (args[0] == "after") {
    const auto offer = doc::OfferOf(session, library, args[2], args[3]);
    if (!offer) return Failed(out, "no src pad " + args[2] + "." + args[3]);
    const auto found = library.Compatible(*offer);
    if (auto* why = std::get_if<std::string>(&found)) return Failed(out, *why);
    w.Key("caps").String(*offer).Key("factories").BeginArray();
    for (const std::string& f : std::get<std::vector<std::string>>(found)) {
      w.String(f);
    }
    w.End();
  } else {  // part
    const std::set<std::string> boxes(args.begin() + 2, args.end());
    const gps::model::Graph part = doc::PartOf(session.graph(), boxes);
    for (const std::string& box : boxes) {
      const auto all = doc::BoxesOf(part, {});
      if (std::ranges::none_of(
              all, [&](const doc::DiagramBox& b) { return b.id == box; })) {
        return Failed(out, "no box " + box);
      }
    }
    w.Key("text").String(doc::WriteConf(part));
  }
  out.Line(w.End().str());
  return 0;
}

// The drawing without what is private, into the file or by itself on stdout.
int Picture(os::JsonOut& out, const gps::model::Graph& graph,
            const std::string& file, doc::PictureScheme scheme,
            const std::string& home) {
  if (!file.empty() && !file.ends_with(".svg")) {
    return Usage(out, "A picture is an .svg file: give it a name like cam.svg");
  }
  const doc::Shareable shared = doc::WithoutPrivate(graph, home);
  const std::string svg = doc::PictureOf(shared.graph, {}, scheme);
  if (file.empty()) {
    for (const std::string& what : shared.taken_out) {
      std::fprintf(stderr, "Not in the picture: %s\n", what.c_str());
    }
    out.Line(svg);
    return 0;
  }
  const std::string path = os::AbsolutePath(file);
  if (auto bad = os::WriteFileAtomic(path, svg)) return Failed(out, *bad);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("path").String(path);
  TakenOut(w, shared.taken_out);
  out.Line(w.End().str());
  return 0;
}

// A link with the whole pipeline in it: nothing is sent.
int Share(os::JsonOut& out, const doc::Session& session,
          const std::string& home) {
  const auto opened = doc::Expand(session.graph(), session.templates());
  if (const auto* why = std::get_if<std::string>(&opened)) {
    return Failed(out, *why);
  }
  const doc::SharedLink link =
      doc::LinkTo(std::get<gps::model::Graph>(opened), home);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("url").String(link.url);
  TakenOut(w, link.left_out);
  out.Line(w.End().str());
  return 0;
}

// The elements of the user's own that a plan has: GStreamer's own programs do
// not look where they are.
std::string OwnIn(const gps::model::Plan& plan, const std::string& plugins) {
  std::set<std::string> own;
  const auto installed = gps::forge::Store(plugins).InstalledModules();
  for (const auto& e : plan.elements) {
    if (installed.contains(e.factory)) own.insert(e.factory);
  }
  std::string names;
  for (const std::string& name : own) names += ", " + name;
  return names.empty() ? names : names.substr(2);
}

// The command alone on stdout; what it cannot say on stderr.
int Launch(os::JsonOut& out, const doc::Session& session,
           const os::Places& places) {
  const auto plan = session.Plan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    return Failed(out, *why);
  }
  const doc::LaunchText launch =
      doc::LaunchOf(std::get<gps::model::Plan>(plan));
  if (launch.text.empty()) {
    return Failed(out, "The pipeline is empty: add an element first");
  }
  for (const std::string& what : launch.left_out) {
    std::fprintf(stderr, "Not in the command: %s\n", what.c_str());
  }
  for (const std::string& what :
       doc::WithoutPrivate(session.graph(), places.home).taken_out) {
    std::fprintf(stderr, "Take out before you show it to others: %s\n",
                 what.c_str());
  }
  if (const std::string own =
          OwnIn(std::get<gps::model::Plan>(plan), places.plugins);
      !own.empty()) {
    std::fprintf(
        stderr,
        "Your own elements in it: %s. GStreamer finds them once you have typed "
        "this in the same terminal:\n  export GST_PLUGIN_PATH=%s:"
        "$GST_PLUGIN_PATH\n",
        own.c_str(), os::InShell(gps::forge::Binaries(places.plugins)).c_str());
  }
  out.Line(launch.text);
  return 0;
}

// Where the boxes go and which way the links run. args: the sizes, --width and
// its number, both, or none.
int LaidOut(os::JsonOut& out, std::vector<std::string> args,
            const doc::Session& session) {
  double width = 0;
  if (const auto flag = std::ranges::find(args, "--width");
      flag != args.end()) {
    char* end = nullptr;
    if (flag + 1 != args.end()) width = std::strtod(flag[1].c_str(), &end);
    if (!end || *end || width <= 0) {
      return Usage(out, "--width needs a number of pixels");
    }
    args.erase(flag, flag + 2);
  }
  if (args.size() > 1) {
    return Usage(out, "The sizes are one text: put it in quotes");
  }
  std::map<std::string, doc::BoxSize> sizes;
  std::map<std::string, gps::layoutengine::Placed> kept;
  if (!args.empty()) {
    const auto given = gps::json::Parse(Input(args[0]));
    if (!given || given->type != gps::json::Value::Type::kObject) {
      return Usage(out,
                   "the sizes are a JSON object: {\"<box>\":"
                   "{\"width\":..,\"height\":..}}");
    }
    for (const auto& [box, size] : given->members) {
      const gps::json::Value* wide = size.Find("width");
      const gps::json::Value* high = size.Find("height");
      if (wide && high) sizes[box] = {wide->number, high->number, {}};
      if (const gps::json::Value* pads = size.Find("pads")) {
        for (const auto& [pad, down] : pads->members) {
          sizes[box].pads[pad] = down.number;
        }
      }
      const gps::json::Value* x = size.Find("x");
      const gps::json::Value* y = size.Find("y");
      if (x && y) kept[box] = {x->number, y->number};
    }
  }
  const auto places = doc::Placement(session.graph(), sizes, kept, width);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("path").String(session.path());
  w.Key("boxes").BeginArray();
  for (const auto& [box, at] : places) {
    const doc::BoxSize size = doc::SizeOf(sizes, box);
    w.BeginObject().Key("id").String(box);
    w.Key("x").Number(at.x).Key("y").Number(at.y);
    w.Key("width").Number(size.width).Key("height").Number(size.height).End();
  }
  w.End().Key("links").BeginArray();
  const auto ways = doc::WaysOf(session.graph(), sizes, places);
  for (std::size_t i = 0; i < ways.size(); ++i) {
    const auto& l = session.graph().links()[i];
    w.BeginObject().Key("src").String(l.src.element);
    w.Key("srcPad").String(gps::model::PadText(l.src));
    w.Key("sink").String(l.sink.element).Key("sinkPad").String(l.sink.name);
    w.Key("way").BeginArray();
    for (const gps::routing::Point& p : ways[i]) {
      w.BeginArray().Number(p.x).Number(p.y).End();
    }
    w.End().End();
  }
  w.End();
  out.Line(w.End().str());
  return 0;
}

// Each file with what it does, then its parameters.
std::string InWords(const std::vector<doc::Example>& examples,
                    const std::string& folder) {
  if (examples.empty()) return "There are no examples in " + folder + ".";
  const auto name = [](const doc::Example& e) {
    return e.path.substr(e.path.rfind('/') + 1);
  };
  std::size_t width = 0;
  for (const doc::Example& e : examples) {
    width = std::max(width, name(e).size());
  }
  std::string text = "In " + folder + ":\n";
  for (const doc::Example& e : examples) {
    std::string file = name(e);
    file.resize(width + 2, ' ');
    text += "\n" + file + e.title;
    for (const doc::Example::Parameter& p : e.parameters) {
      text += "\n    " + p.name + ": " + p.what;
    }
  }
  return text +
         "\n\nTo play one: gps-run <file> <parameter>=<value>\n"
         "What more there is to say about it stands at the top of its file.";
}

int Examples(os::JsonOut& out, const std::string& folder) {
  if (out.ForPerson()) {
    out.Line(InWords(doc::Examples(folder), folder));
    return 0;
  }
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("examples").BeginArray();
  for (const doc::Example& e : doc::Examples(folder)) {
    w.BeginObject().Key("title").String(e.title).Key("path").String(e.path);
    w.Key("words").String(e.words).Key("parameters").BeginArray();
    for (const doc::Example::Parameter& p : e.parameters) {
      w.BeginObject().Key("name").String(p.name);
      w.Key("what").String(p.what).End();
    }
    w.End().End();
  }
  out.Line(w.End().End().str());
  return 0;
}

std::optional<doc::Backup> Find(const doc::Backups& backups,
                                const std::string& id) {
  for (doc::Backup& b : backups.List()) {
    if (b.id == id) return b;
  }
  return std::nullopt;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, Help(), gps::gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  std::vector<std::string> args(argv + 1, argv + argc);
  const std::string command = args.empty() ? "" : args[0];
  const auto* known = std::ranges::find(kCommands, command, &Command::name);
  if (known == kCommands.end()) {
    return Usage(out,
                 (command.empty() ? "What shall it do?"
                                  : "There is no command " + command + ".") +
                     " gps-edit --help lists the commands");
  }
  doc::PictureScheme scheme = doc::PictureScheme::kBoth;
  if (command == "picture") {
    const bool light = std::erase(args, "--light") > 0;
    const bool dark = std::erase(args, "--dark") > 0;
    if (light != dark) {
      scheme = light ? doc::PictureScheme::kLight : doc::PictureScheme::kDark;
    }
  }
  if (args.size() <= known->fewest || args.size() - 1 > known->most) {
    return Usage(out, "gps-edit " + Typed(*known));
  }

  const os::Places places = os::places();
  doc::Backups backups(places.backups);
  if (command == "operations") {
    out.Line(doc::OperationsJson());
    return 0;
  }
  if (command == "examples") return Examples(out, places.examples);
  if (command == "versions") return Versions(out, os::AbsolutePath(args[1]));
  if (command == "backups") return Backups(out, backups);
  if (command == "discard") {
    const auto backup = Find(backups, args[1]);
    if (!backup) return Failed(out, "no backup " + args[1]);
    if (backup->in_use) {
      return Failed(out, args[1] + " belongs to a window that is open");
    }
    backups.Remove(args[1]);
    return Backups(out, backups);
  }
  const std::string& library = places.templates;  // the user's, writable
  if (command == "templates") return Templates(out, places);
  if (command == "template-rename") {
    return Library(out, places, doc::RenameTemplate(library, args[1], args[2]));
  }
  if (command == "template-remove") {
    return Library(out, places,
                   doc::RemoveTemplate(library, args[1], places.trash));
  }
  if (command == "template-export") {
    return Library(
        out, places,
        doc::ExportTemplate(library, args[1], os::AbsolutePath(args[2])));
  }
  if (command == "template-import") {
    const auto imported = doc::ImportTemplate(
        library, os::AbsolutePath(args[1]), args.size() == 3 ? args[2] : "");
    const auto* why = std::get_if<std::string>(&imported);
    return Library(out, places,
                   why ? std::optional<std::string>(*why) : std::nullopt);
  }

  std::string why;
  if (!gps::gst::Init(nullptr, nullptr, &why)) {  // doc.templates reads caps
    return Usage(out, "GStreamer cannot start: " + why);
  }
  gps::engine::SupervisorEngine engine(
      {places.worker, {gps::forge::Binaries(places.plugins)}});
  doc::Session session(engine, places.TemplateLibraries(), places.projects);

  const std::string path =
      os::AbsolutePath(command == "recover" ? args[2] : args[1]);
  if (command == "new") {
    if (auto bad = session.Save(path, false)) return Failed(out, *bad);
  } else if (command == "recover") {  // into a file of its own, then it goes
    const std::optional<doc::Backup> backup = Find(backups, args[1]);
    if (!backup) return Failed(out, "no backup " + args[1]);
    if (auto bad = session.Restore("", backup->text)) return Failed(out, *bad);
    if (auto bad = session.Save(path, false)) return Failed(out, *bad);
    if (!backup->in_use) backups.Remove(backup->id);
  } else if (auto bad = session.Open(path)) {
    return Failed(out, *bad);
  }
  if (command == "restore") {
    std::string found;
    for (const doc::Version& v : doc::Versions(session.path())) {
      if (found.empty() && v.saved == args[2]) found = v.path;
    }
    if (found.empty()) return Failed(out, "no version of " + args[2]);
    if (auto bad = session.BackTo(found)) return Failed(out, *bad);
    if (auto bad = session.Save("", false)) return Failed(out, *bad);
  }
  if (command == "flows") return Flows(out, session);
  if (command == "fix") return Fix(out, session, engine);
  if (command == "picture") {
    return Picture(out, session.graph(), args.size() == 3 ? args[2] : "",
                   scheme, places.home);
  }
  if (command == "launch") return Launch(out, session, places);
  if (command == "share") return Share(out, session, places.home);
  if (command == "layout") {
    return LaidOut(out, {args.begin() + 2, args.end()}, session);
  }
  if (command == "view" || command == "box" || command == "link" ||
      command == "after" || command == "part") {
    return Viewed(out, args, session, engine);
  }
  gps::json::Writer w;
  if (command == "edit") {
    const std::optional<gps::json::Value> operations =
        gps::json::Parse(Input(args[2]));
    if (!operations || operations->type != gps::json::Value::Type::kArray) {
      return Usage(out, "the operations are a JSON list: [{\"op\":..}, ..]");
    }
    doc::Edited edited;
    const doc::Why not_done =
        session.Edit([&](gps::model::Graph& g) -> doc::Why {
          auto done = doc::Apply(g, engine, session.templates(), *operations,
                                 [] { return false; });
          if (auto* bad = std::get_if<std::string>(&done)) return *bad;
          edited = std::get<doc::Edited>(std::move(done));
          return std::nullopt;
        });
    if (not_done) return Failed(out, Refusal(*not_done, session.graph()));
    if (auto bad = session.Save("", false)) return Failed(out, *bad);
    Document(w, session);
    doc::Write(w, edited);
  } else {
    Document(w, session);
  }
  out.Line(w.End().str());
  return 0;
}
