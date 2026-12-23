// main.cc – gps-project: projects, folders of pipelines, from the command line
// (docs/v3/step8-core.md, 8g).
//   gps-project new <folder>          the folder, its main pipeline, its file
//   gps-project add <folder> <name>   one more, empty pipeline in it
//   gps-project remove <pipeline.conf>   out of it, the file to the trash
//   gps-project show <folder | file.gpsproj>
//   gps-project record <pipeline.conf>   it was saved: its project learns it
//   gps-project forget <pipeline.conf>   it left its project
//   gps-project list                  the user's projects
//   gps-project using <template>      the projects that use it
// One JSON line; exit 0 done, 1 not done, 2 usage. A gate: it reads arguments,
// wires the modules and holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/projectfile/projectfile.h"
#include "doc/templates/templates.h"
#include "gst/base/init.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace os = gps::os;

const char* const kHelp = R"(Usage: gps-project <command> ...

Projects: a folder that keeps the pipelines of one job together.

  list                      Yours
  new <folder>              A folder with a first pipeline
  show <folder>             Its pipelines and the templates they use
  add <folder> <name>       One more pipeline, empty
  remove <pipeline.conf>    Out of its project, the file to the trash
  record <pipeline.conf>    It was changed: its project is brought up to date
  forget <pipeline.conf>    Its file is gone: its project forgets it
  using <template>          The projects that use a template

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 done, 1 not done, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-project new <folder> | add <folder> <name> | remove <pipeline.conf> "
    "| show <folder | file.gpsproj> | record "
    "<pipeline.conf> | forget <pipeline.conf> | list | using <template>";

int Usage(os::JsonOut& out, const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  out.Line(gps::wire::ToJson(gps::wire::ErrorReply{message}));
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

void Used(gps::json::Writer& w, const doc::TemplatesUsed& used) {
  w.BeginObject();
  for (const auto& [name, revision] : used) w.Key(name).Integer(revision);
  w.End();
}

int Show(os::JsonOut& out, const std::string& path) {
  if (!os::Exists(path)) return Failed(out, "there is no project at " + path);
  const doc::ProjectFile p = doc::ProjectFile::Load(path);
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("path").String(p.path());
  w.Key("name").String(p.name()).Key("confs").BeginArray();
  for (const std::string& conf : p.Confs()) {
    w.BeginObject().Key("file").String(conf).Key("templates");
    Used(w, p.TemplatesOf(conf));
    w.End();
  }
  w.End().Key("templates");
  Used(w, p.Templates());
  const doc::ProjectContents there = doc::ContentsOf(os::FolderOf(path));
  for (const auto& [key, files] : {std::pair{"pipelines", &there.pipelines},
                                   std::pair{"copies", &there.templates}}) {
    w.Key(key).BeginArray();  // the files on the disk
    for (const std::string& file : *files) w.String(file);
    w.End();
  }
  out.Line(w.End().str());
  return 0;
}

int Paths(os::JsonOut& out, const std::vector<std::string>& projects) {
  gps::json::Writer w;
  w.BeginObject().Key("ok").Boolean(true).Key("projects").BeginArray();
  for (const std::string& p : projects) w.String(p);
  out.Line(w.End().End().str());
  return 0;
}

// The project a pipeline's change goes to, written and remembered.
int Changed(os::JsonOut& out, const os::Places& places, const std::string& conf,
            bool forget) {
  const std::optional<std::string> project = doc::ProjectFile::Of(conf);
  if (!project) return Failed(out, conf + " is not part of a project");
  doc::ProjectFile p = doc::ProjectFile::Load(*project);
  if (forget) {
    if (!p.Forget(conf)) return Failed(out, conf + " is not in its project");
  } else {
    const auto read = doc::ReadConf(os::ReadFile(conf).value_or(""));
    if (const auto* e = std::get_if<doc::ConfError>(&read)) {
      return Failed(out, conf + ": " + e->text());
    }
    std::string why;
    if (!gps::gst::Init(nullptr, nullptr, &why)) {  // templates read caps
      return Usage(out, "GStreamer cannot start: " + why);
    }
    p.Record(conf, std::get<gps::model::Graph>(read),
             doc::FileSource(os::FolderOf(conf), places.TemplateLibraries()));
  }
  if (auto why = p.Save()) return Failed(out, *why);
  if (auto why = doc::RememberProject(places.projects, p.path())) {
    return Failed(out, *why);
  }
  return Show(out, p.path());
}

// What was made is told as its project now is.
int Told(os::JsonOut& out, const doc::Made& made) {
  if (!made.why.empty()) return Failed(out, made.why);
  return Show(out, doc::ProjectFile::PathFor(os::FolderOf(made.conf)));
}

int Remove(os::JsonOut& out, const os::Places& places,
           const std::string& conf) {
  if (auto why = doc::RemovePipeline(conf, places.trash)) {
    return Failed(out, *why);
  }
  const std::string project = doc::ProjectFile::PathFor(os::FolderOf(conf));
  if (os::Exists(project)) return Show(out, project);
  gps::json::Writer w;
  out.Line(w.BeginObject().Key("ok").Boolean(true).End().str());
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Helped(argc, argv, kHelp)) return 0;
  os::JsonOut out;
  const std::vector<std::string> args(argv + 1, argv + argc);
  const std::string command = args.empty() ? "" : args[0];
  const os::Places places = os::places();
  if (command == "list" && args.size() == 1) {
    return Paths(out, doc::Projects(places.projects));
  }
  if (command == "add" && args.size() == 3) {
    return Told(out, doc::AddPipeline(os::AbsolutePath(args[1]), args[2],
                                      places.projects));
  }
  if (args.size() != 2) return Usage(out, kUsage);
  const std::string path = os::AbsolutePath(args[1]);
  if (command == "new") {
    return Told(out, doc::NewProject(path, places.projects));
  }
  if (command == "remove") return Remove(out, places, path);
  if (command == "show") {
    return Show(out,
                os::IsFolder(path) ? doc::ProjectFile::PathFor(path) : path);
  }
  if (command == "record") return Changed(out, places, path, false);
  if (command == "forget") return Changed(out, places, path, true);
  if (command == "using") {
    return Paths(out, doc::ProjectsUsing(places.projects, args[1]));
  }
  return Usage(out, kUsage);
}
