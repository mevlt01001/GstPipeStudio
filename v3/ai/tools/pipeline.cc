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
#include "doc/session/session.h"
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

std::string ValidationJson(const doc::Validation& v) {
  return wire::ToJson(wire::Validation{v.report, v.left});
}

}  // namespace

// ---- the tools

Answer GetPipelineState(const Studio& studio, const json::Value&, const Stop&) {
  const doc::Session& s = studio.session;
  json::Writer w;
  w.BeginObject()
      .Key("graph")
      .Raw(wire::ToJson(s.graph()))
      .Key("path")
      .String(s.path())
      .Key("modified")
      .Boolean(s.modified());
  w.Key("validation");
  if (s.validation()) {
    w.Raw(ValidationJson(*s.validation()));
  } else {
    w.Null();
  }
  return {w.End().str()};
}

Answer EditPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop& stop) {
  doc::Edited edited;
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
  return {w.Key("graph").Raw(wire::ToJson(studio.session.graph())).End().str()};
}

Answer ValidatePipeline(const Studio& studio, const json::Value&,
                        const Stop& stop) {
  if (IsEmpty(studio.session.graph())) {
    return {
        R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"};
  }
  const auto answer = studio.session.Validate(engine::CancelToken(stop));
  if (auto* why = std::get_if<std::string>(&answer)) return No(*why);
  return {ValidationJson(std::get<doc::Validation>(answer))};
}

Answer OpenPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  if (auto why = studio.session.Open(Text(arguments, "path"))) return No(*why);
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
  if (auto why = studio.session.Save(Text(arguments, "path"),
                                     Flag(arguments, "overwrite", false))) {
    return No(*why);
  }
  json::Writer w;
  return {
      w.BeginObject().Key("path").String(studio.session.path()).End().str()};
}

}  // namespace gps::ai
