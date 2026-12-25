// pipeline.cc – the tools of the document: edit, validate, open, save. See
// table.h.
// SPDX-License-Identifier: MIT
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "doc/editops/editops.h"
#include "doc/editrules/editrules.h"
#include "doc/problems/problems.h"
#include "doc/remedy/remedy.h"
#include "doc/session/session.h"
#include "doc/timeline/timeline.h"
#include "engine/api/api.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

using doc::Why;

Answer No(const std::string& why) { return {why, false}; }

bool IsEmpty(const model::Graph& g) {
  return g.elements().empty() && g.templates().empty();
}

// What to know of the file; nullptr: nothing.
const char* DiskNote(doc::OnDisk disk) {
  switch (disk) {
    case doc::OnDisk::kSame:
      return nullptr;
    case doc::OnDisk::kTaken:
      return "another program changed the file: this is what it holds now";
    case doc::OnDisk::kChanged:
      return "another program changed the file, and this has changes that are "
             "not saved: ask the user before save_pipeline with overwrite";
    case doc::OnDisk::kBroken:
      return "another program changed the file, and it cannot be read now";
    case doc::OnDisk::kGone:
      return "the file is no longer there: save_pipeline writes it again";
  }
  return nullptr;
}

// What a remedy is known for comes with it, ready to be done.
std::string MendOf(const doc::Validation& v, const model::Graph& graph) {
  json::Writer w;
  w.BeginArray();
  bool any = false;
  for (const doc::Problem& problem : doc::ProblemsOf(v)) {
    if (!problem.remedy || !doc::Fits(*problem.remedy, graph)) continue;
    doc::Write(w, *problem.remedy);
    any = true;
  }
  return any ? w.End().str() : "";
}

// What still keeps a good pipeline from running, in words: `complete` alone is
// easily overlooked.
std::string StillOpen(const engine::Report& report) {
  if (report.status != engine::Report::Status::kOk || report.complete) {
    return "";
  }
  for (const engine::PadReport& p : report.pads) {
    if (!p.is_src || !p.temporary_end) continue;
    return "Not finished: " + p.element + "." + p.identity +
           " goes nowhere, and a run is refused until it is linked.";
  }
  return "";
}

std::string ValidationJson(const doc::Validation& v,
                           const model::Graph& graph) {
  wire::Validation said{v.report, v.left, MendOf(v, graph)};
  if (said.report.message.empty()) said.report.message = StillOpen(v.report);
  return wire::ToJson(said);
}

}  // namespace

// ---- the tools

Answer GetPipelineState(const Studio& studio, const json::Value&, const Stop&) {
  // The user may have the same file open, or change it in an editor; the window
  // looks after its own.
  const bool live = studio.desk && studio.desk->live();
  const doc::OnDisk disk =
      live ? doc::OnDisk::kSame : studio.session.CheckDisk();
  const doc::Session& s = studio.session;
  json::Writer w;
  w.BeginObject();
  if (const char* note = DiskNote(disk)) w.Key("file").String(note);
  if (studio.desk) {
    w.Key("where").String(live ? "in front of the user, in the studio's window"
                               : "your own, in memory");
  }
  w.Key("graph")
      .Raw(wire::ToJson(s.graph()))
      .Key("path")
      .String(s.path())
      .Key("modified")
      .Boolean(s.modified());
  w.Key("validation");
  if (s.validation()) {
    w.Raw(ValidationJson(*s.validation(), s.graph()));
  } else {
    w.Null();
  }
  return {w.End().str()};
}

Answer EditPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop& stop) {
  doc::Edited edited;
  const model::Graph before = studio.session.graph();
  const Why why = studio.session.Edit([&](model::Graph& graph) -> Why {
    auto done = doc::Apply(graph, studio.engine, studio.session.templates(),
                           *arguments.Find("operations"), stop);
    if (auto* bad = std::get_if<std::string>(&done)) return *bad;
    edited = std::get<doc::Edited>(std::move(done));
    return std::nullopt;
  });
  if (why) return No(*why);
  json::Writer w;
  w.BeginObject().Key("ok").Boolean(true);
  doc::Write(w, edited);
  const model::Graph& after = studio.session.graph();
  return {w.Key("graph").Raw(wire::ToJson(after)).End().str(), true,
          doc::Difference(before, after)};
}

Answer ValidatePipeline(const Studio& studio, const json::Value&,
                        const Stop& stop) {
  if (IsEmpty(studio.session.graph())) {
    return {
        R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"};
  }
  const auto answer = studio.session.Validate(engine::CancelToken(stop));
  if (auto* why = std::get_if<std::string>(&answer)) return No(*why);
  const auto& found = std::get<doc::Validation>(answer);
  const engine::Report& report = found.report;
  return {ValidationJson(found, studio.session.graph()), true,
          "checked it: " +
              (report.status != engine::Report::Status::kOk ? report.message
               : report.complete ? std::string("it works")
                                 : std::string("so far it works"))};
}

Answer OpenPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  const std::string path = Text(arguments, "path");
  if (auto why = studio.desk && studio.desk->live()
                     ? studio.desk->Open(path)
                     : studio.session.Open(path)) {
    return No(*why);
  }
  const doc::Session& s = studio.session;
  json::Writer w;
  w.BeginObject()
      .Key("path")
      .String(s.path())
      .Key("modified")
      .Boolean(s.modified())
      .Key("graph")
      .Raw(wire::ToJson(s.graph()));
  return {w.End().str()};
}

Answer SavePipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  const std::string path = Text(arguments, "path");
  const bool overwrite = Flag(arguments, "overwrite", false);
  if (auto why = studio.desk && studio.desk->live()
                     ? studio.desk->Save(path, overwrite)
                     : studio.session.Save(path, overwrite)) {
    return No(*why);
  }
  const std::string& file = studio.session.path();
  json::Writer w;
  return {w.BeginObject().Key("path").String(file).End().str(), true,
          "saved " + file.substr(file.rfind('/') + 1)};
}

}  // namespace gps::ai
