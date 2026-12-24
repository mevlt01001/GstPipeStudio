// main.cc – gps-edit: a pipeline document made and changed from the command
// line, with the same edit operations as the MCP's edit_pipeline.
//   gps-edit new <pipeline.conf>
//   gps-edit show <pipeline.conf>
//   gps-edit edit <pipeline.conf> <operations JSON | ->
//   gps-edit operations
//   gps-edit view <pipeline.conf>       its boxes and their pads
//   gps-edit box <pipeline.conf> <box>  what a box shows
//   gps-edit link <pipeline.conf> <element> <src pad>
//       what a link shows; the pad as in the .conf: src, src_%u#0
//   gps-edit after <pipeline.conf> <element> <src pad>
//       the factories that can follow it
//   gps-edit layout <pipeline.conf> [<sizes JSON | ->] [--width <pixels>]
//       where its boxes go, in rows no wider than that, and which way the links
//       run; {"<box>":{"width","height"}}, "pads":{"<pad>":<from the top>}, and
//       "x","y" of one that stays
//   gps-edit part <pipeline.conf> <box>...
//       them and the links between them as a .conf text, for add_part
//   gps-edit examples                   the pipelines that come with the studio
//   gps-edit versions <pipeline.conf>
//       what saves went over, and what each of them did
//   gps-edit restore <pipeline.conf> <saved>
//       back to one of them; what it goes over is a version too
//   gps-edit backups                    hot exit's, not saved
//   gps-edit recover <backup id> <pipeline.conf>
//   gps-edit discard <backup id>
//   gps-edit templates                  the library's and GPS_TEMPLATE_PATH's
//   gps-edit template-rename <name> <new name>    the user's library only
//   gps-edit template-remove <name>               to the trash
//   gps-edit template-export <name> <file.conf>
//   gps-edit template-import <file.conf> [<name>]
// One JSON line on stdout; logs on stderr. Exit: 0 done, 1 not done (the file
// is as it was), 2 usage or GStreamer cannot start. Each call opens the file,
// does one thing and writes it: the file is the state. It reads arguments,
// wires the modules and turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <iterator>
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
#include "doc/library/library.h"
#include "doc/session/session.h"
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
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "routing/routing.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace os = gps::os;
namespace wire = gps::wire;

const char* const kHelp = R"(Usage: gps-edit <command> ...

Makes and changes a pipeline's file, one step at a time.

The pipeline
  new <pipeline.conf>                     An empty one
  show <pipeline.conf>                    All that is in it
  edit <pipeline.conf> <operations | ->   Changes it: a JSON list, - from stdin
  operations                              What an edit can do, and its fields
  examples                                The pipelines that come with
                                          GstPipeStudio: copy one to begin
  versions <pipeline.conf>                What earlier saves went over
  restore <pipeline.conf> <saved>         Back to one of them

Its picture
  view <pipeline.conf>                    The boxes and their pads
  box <pipeline.conf> <box>               What one box shows
  link <pipeline.conf> <element> <pad>    What the link from a src pad shows
  flows <pipeline.conf>                   Checks it: what each link carries
  after <pipeline.conf> <element> <pad>   The elements that can come next
  layout <pipeline.conf> [<sizes | ->] [--width <pixels>]
                                          Where the boxes go, and the links
  part <pipeline.conf> <box>...           Some of it, to add to another

Templates: pipelines used as one box in others
  templates
  template-rename <name> <new name>
  template-remove <name>                  To the trash
  template-export <name> <file.conf>
  template-import <file.conf> [<name>]

What the window kept and did not save
  backups
  recover <backup id> <pipeline.conf>
  discard <backup id>

Example
  gps-edit new cam.conf
  gps-edit edit cam.conf '[{"op":"add_element","factory":"videotestsrc","id":"s"},
                          {"op":"add_after","element":"s","factory":"autovideosink"}]'

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 done, 1 not done and the file is as it was, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-edit new <pipeline.conf> | show <pipeline.conf> | edit "
    "<pipeline.conf> <operations JSON | -> | operations | examples | "
    "view <pipeline.conf> "
    "| box <pipeline.conf> <box> | link <pipeline.conf> <element> <src pad> "
    "| flows <pipeline.conf> "
    "| after <pipeline.conf> <element> <src pad> "
    "| layout <pipeline.conf> [<sizes JSON | ->] [--width <pixels>] "
    "| part <pipeline.conf> <box>... "
    "| versions <pipeline.conf> | restore <pipeline.conf> <saved> "
    "<pipeline.conf> | backups | recover <backup id> <pipeline.conf> | "
    "discard <backup id> | templates | template-rename <name> <new name> | "
    "template-remove <name> | template-export <name> <file.conf> | "
    "template-import <file.conf> [<name>]";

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
    } else if (const auto* r = std::get_if<doc::ReferenceView>(&shown)) {
      w.Key("kind").String("reference").Key("id").String(r->id);
      w.Key("template").String(r->template_name).Key("parameters").BeginArray();
      for (const std::string& p : r->parameters) w.String(p);
      w.End();
      Values(w, r->values);
    } else {
      return Failed(out, "no box " + args[2] + ", or its factory is not known");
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
  if (args.size() > 1) return Usage(out, kUsage);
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

int Examples(os::JsonOut& out, const std::string& folder) {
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
  if (os::Answered(argc, argv, kHelp, gps::gst::LibraryVersion())) return 0;
  os::JsonOut out;
  const std::vector<std::string> args(argv + 1, argv + argc);
  const std::string command = args.empty() ? "" : args[0];
  const os::Places places = os::places();
  doc::Backups backups(places.backups);
  if (command == "operations" && args.size() == 1) {
    out.Line(doc::OperationsJson());
    return 0;
  }
  if (command == "examples" && args.size() == 1) {
    return Examples(out, places.examples);
  }
  if (command == "versions" && args.size() == 2) {
    return Versions(out, os::AbsolutePath(args[1]));
  }
  if (command == "backups" && args.size() == 1) return Backups(out, backups);
  if (command == "discard" && args.size() == 2) {
    const auto backup = Find(backups, args[1]);
    if (!backup) return Failed(out, "no backup " + args[1]);
    if (backup->in_use) {
      return Failed(out, args[1] + " belongs to a window that is open");
    }
    backups.Remove(args[1]);
    return Backups(out, backups);
  }
  const std::string& library = places.templates;  // the user's, writable
  if (command == "templates" && args.size() == 1) {
    return Templates(out, places);
  }
  if (command == "template-rename" && args.size() == 3) {
    return Library(out, places, doc::RenameTemplate(library, args[1], args[2]));
  }
  if (command == "template-remove" && args.size() == 2) {
    return Library(out, places,
                   doc::RemoveTemplate(library, args[1], places.trash));
  }
  if (command == "template-export" && args.size() == 3) {
    return Library(
        out, places,
        doc::ExportTemplate(library, args[1], os::AbsolutePath(args[2])));
  }
  if (command == "template-import" && (args.size() == 2 || args.size() == 3)) {
    const auto imported = doc::ImportTemplate(
        library, os::AbsolutePath(args[1]), args.size() == 3 ? args[2] : "");
    const auto* why = std::get_if<std::string>(&imported);
    return Library(out, places,
                   why ? std::optional<std::string>(*why) : std::nullopt);
  }
  const bool fits =
      (command == "new" && args.size() == 2) ||
      (command == "show" && args.size() == 2) ||
      (command == "edit" && args.size() == 3) ||
      ((command == "view" || command == "flows") && args.size() == 2) ||
      ((command == "box" || command == "restore") && args.size() == 3) ||
      ((command == "link" || command == "after") && args.size() == 4) ||
      (command == "part" && args.size() >= 3) ||
      (command == "layout" && args.size() >= 2 && args.size() <= 5) ||
      (command == "recover" && args.size() == 3);
  if (!fits) return Usage(out, kUsage);
  const std::string path =
      os::AbsolutePath(command == "recover" ? args[2] : args[1]);

  std::string why;
  if (!gps::gst::Init(nullptr, nullptr, &why)) {  // doc.templates reads caps
    return Usage(out, "GStreamer cannot start: " + why);
  }
  gps::engine::SupervisorEngine engine(
      {places.worker, {gps::forge::Binaries(places.plugins)}});
  doc::Session session(engine, places.TemplateLibraries(), places.projects);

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
    if (not_done) return Failed(out, *not_done);
    if (auto bad = session.Save("", false)) return Failed(out, *bad);
    Document(w, session);
    doc::Write(w, edited);
  } else {
    Document(w, session);
  }
  out.Line(w.End().str());
  return 0;
}
