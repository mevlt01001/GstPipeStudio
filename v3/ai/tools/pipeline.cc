// pipeline.cc – the tools of the document: edit, validate, open, save. See
// table.h.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "doc/editrules/editrules.h"
#include "doc/importing/importing.h"
#include "doc/session/session.h"
#include "engine/api/api.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "wire/wire.h"

namespace gps::ai {

// One edit_pipeline call at work.
struct Editing {
  model::Graph& graph;
  engine::Engine& engine;
  doc::Editor editor;
  std::map<std::string, std::string> called =
      {};  // by the id a new element was given in this call: its name
  std::vector<std::string> created = {}, warnings = {};

  std::string element(const json::Value& operation, const char* field) const {
    const std::string name = text(operation, field);
    const auto it = called.find(name);
    return it == called.end() ? name : it->second;
  }
};

namespace {

using doc::Why;
using Type = Argument::Type;

constexpr bool kRequired = true;
constexpr std::int64_t kImportProbeMs =
    1000;  // add_gst_launch plays what it adds, to find pads that come later

Answer no(const std::string& why) { return {why, false}; }

bool IsEmpty(const model::Graph& g) {
  return g.elements().empty() && g.templates().empty();
}

void list(json::Writer& w, const std::vector<std::string>& all) {
  w.BeginArray();
  for (const std::string& s : all) w.string(s);
  w.end();
}

std::string ValidationJson(const doc::Validation& v) {
  return wire::ToJson(wire::Validation{v.report, v.left});
}

// ---- the operations

Why clear(Editing& e, const json::Value&) {
  e.graph = model::Graph{};
  e.called.clear();
  return std::nullopt;
}

using Added = std::variant<doc::Editor::Added, std::string>;

doc::Values PropertiesOf(const json::Value& op, const char* field) {
  doc::Values properties;
  if (const json::Value* all = given(op, field)) {
    for (const auto& [name, value] : all->members) {
      if (value.type != json::Value::Type::kNull) {
        properties[name] = TextOf(value);
      }
    }
  }
  return properties;
}

Why named(Editing& e, const json::Value& op, const Added& added) {
  if (auto* why = std::get_if<std::string>(&added)) return *why;
  const std::string& name = std::get<doc::Editor::Added>(added).names[0];
  e.created.push_back(name);
  for (const char* field : {"alias", "id"}) {
    if (given(op, field)) e.called[text(op, field)] = name;
  }
  return std::nullopt;
}

// gst-launch's way to set a pad's property, which some know.
Why PadPropertyProblem(const std::string& property) {
  if (property.find("::") == std::string::npos) return std::nullopt;
  return property +
         " is a property of a pad, not of the element: give it as sinkPadProps "
         "{\"" +
         property.substr(property.find("::") + 2) +
         "\": ..} to connect, or to set_sink_pad_props when it is linked";
}

Why AddElement(Editing& e, const json::Value& op) {
  const doc::Values properties = PropertiesOf(op, "props");
  for (const auto& p : properties) {
    if (auto why = PadPropertyProblem(p.first)) return why;
  }
  return named(e, op, e.editor.add(text(op, "factory"), properties));
}
Why AddTemplate(Editing& e, const json::Value& op) {
  return named(
      e, op,
      e.editor.AddTemplate(text(op, "template"), PropertiesOf(op, "props")));
}

using Changes =
    std::map<std::string, std::optional<std::string>>;  // nullopt: the default

std::optional<std::string> ChangeTo(const json::Value& v) {
  return v.type == json::Value::Type::kNull
             ? std::nullopt
             : std::optional<std::string>(TextOf(v));
}
Changes ChangesIn(const json::Value& object) {
  Changes out;
  for (const auto& [name, v] : object.members) out[name] = ChangeTo(v);
  return out;
}

Why SetProperty(Editing& e, const json::Value& op) {
  const json::Value* several = given(op, "properties");
  const json::Value* value = op.find("value");
  const std::string property = text(op, "property");
  if (several ? value || !property.empty() : property.empty()) {
    return "give either property and value, or properties";
  }
  if (!several && !value) {
    return "value is missing; null is the property's default";
  }
  const Changes values =
      several ? ChangesIn(*several) : Changes{{property, ChangeTo(*value)}};
  for (const auto& v : values) {
    if (auto why = PadPropertyProblem(v.first)) return why;
  }
  return e.editor.SetProperties(e.element(op, "element"), values);
}

Why AddLaunch(Editing& e, const json::Value& op) {
  const auto answer = e.engine.import(text(op, "description"), kImportProbeMs);
  if (auto* why = std::get_if<std::string>(&answer)) return *why;
  const auto& imported = std::get<model::Imported>(answer);
  for (const std::string& name :
       e.editor.append(doc::GraphOf(imported)).names) {
    e.created.push_back(name);
  }
  e.warnings.insert(e.warnings.end(), imported.warnings.begin(),
                    imported.warnings.end());
  return std::nullopt;
}

const Operation* OperationNamed(const std::string& name) {
  for (const Operation& o : operations()) {
    if (o.name == name) return &o;
  }
  return nullptr;
}

Why done(Editing& editing, const json::Value& op, size_t number) {
  const std::string where = "op[" + std::to_string(number) + "] ";
  if (op.type != json::Value::Type::kObject) return where + "is no object";
  const std::string name = text(op, "op");
  const Operation* operation = OperationNamed(name);
  if (!operation) {
    std::string all;
    for (const Operation& o : operations()) {
      all += (all.empty() ? "" : ", ") + o.name;
    }
    return where +
           (name.empty() ? "has no op" : "unknown operation \"" + name + "\"") +
           "; there are " + all;
  }
  json::Value fields = op;
  auto& members = fields.members;
  members.erase(std::remove_if(members.begin(), members.end(),
                               [](const auto& m) { return m.first == "op"; }),
                members.end());
  Why why = problem(operation->arguments, fields);
  if (!why) why = operation->run(editing, fields);
  return why ? Why(where + name + ": " + *why) : std::nullopt;
}

}  // namespace

const std::vector<Operation>& operations() {
  static const Argument kElement{
      "element", Type::kText,
      "the element's name, or the id it got in this call", kRequired};
  static const Argument kSrc{"src", Type::kText,
                             "the element the link comes from", kRequired};
  static const Argument kSrcPad{"srcPad", Type::kText,
                                "its src pad; not needed when it has only one"};
  static const Argument kLinkedPad{"srcPad", Type::kText,
                                   "the pad the link comes from; not needed "
                                   "when the element has only one link out"};
  static const std::vector<Operation> kAll{
      {"clear", "empties the document", {}, clear},
      {"add_element",
       "adds an element; with an `id`, later operations of the same call can "
       "name it by that",
       {{"factory", Type::kText, "which element: the factory's name",
         kRequired},
        {"id", Type::kText, "what later operations of this call name it by"},
        {"props", Type::kObject, "its properties, {name: value}"},
        {"alias", Type::kText},
        {"x", Type::kNumber},
        {"y", Type::kNumber}},
       AddElement},
      {"add_template",
       "adds a saved pipeline as one element; set its parameters in `props`, "
       "link it as any other",
       {{"template", Type::kText, "its name in list_templates", kRequired},
        {"id", Type::kText, "what later operations of this call name it by"},
        {"props", Type::kObject, "its parameters, {name: value}"},
        {"alias", Type::kText},
        {"x", Type::kNumber},
        {"y", Type::kNumber}},
       AddTemplate},
      {"remove_element",
       "removes it with its links; with `autoHeal` (true when not given) what "
       "it stood between is linked",
       {kElement,
        {"autoHeal", Type::kFlag,
         "link what it stood between; true when not given"}},
       [](Editing& e, const json::Value& op) {
         return e.editor.remove(e.element(op, "element"),
                                flag(op, "autoHeal", true));
       }},
      {"set_property",
       "sets one property (`property`, `value`) or several (`properties`); "
       "null is the default",
       {kElement,
        {"property", Type::kText, "the property's name"},
        {"value", Type::kText, "its value; null: the default", false, true},
        {"properties", Type::kObject,
         "several, {name: value}, in place of property and value", false,
         true}},
       SetProperty},
      {"connect",
       "links two elements; a Request pad is asked for by it",
       {kSrc,
        {"sink", Type::kText, "the element it goes to", kRequired},
        kSrcPad,
        {"sinkPad", Type::kText,
         "the sink pad of the other element; not needed when it has only one"},
        {"caps", Type::kText,
         "what the link must carry: video/x-raw,width=1280"},
        {"sinkPadProps", Type::kObject,
         "properties of the sink pad, {name: value}: where compositor puts "
         "this picture, {\"xpos\": 640}",
         false, true}},
       [](Editing& e, const json::Value& op) {
         return e.editor.connect({e.element(op, "src"), text(op, "srcPad"),
                                  e.element(op, "sink"), text(op, "sinkPad")},
                                 text(op, "caps"),
                                 PropertiesOf(op, "sinkPadProps"));
       }},
      {"disconnect",
       "removes a link; a Request pad goes with it",
       {kSrc, kLinkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.disconnect(e.element(op, "src"), text(op, "srcPad"));
       }},
      {"set_link_caps",
       "sets what a link must carry",
       {kSrc,
        {"caps", Type::kText,
         "the caps, video/x-raw,format=RGBA,width=1280; empty: anything",
         kRequired},
        kLinkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.SetCaps(e.element(op, "src"), text(op, "srcPad"),
                                 text(op, "caps"));
       }},
      {"set_sink_pad_props",
       "sets properties of the sink pad a link goes to (compositor's `xpos`, "
       "`ypos`, `alpha`); null is the default",
       {kSrc,
        {"sinkPadProps", Type::kObject,
         "properties of the sink pad, {name: value}: where compositor puts "
         "this picture, {\"xpos\": 640}",
         kRequired, true},
        kLinkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.SetSinkPadProperties(
             e.element(op, "src"), text(op, "srcPad"),
             ChangesIn(*op.find("sinkPadProps")));
       }},
      {"expose_param",
       "makes a property a run-time parameter: `gps-run <file> <name>=<value>`",
       {{"name", Type::kText, "the parameter's name", kRequired},
        kElement,
        {"property", Type::kText, "the property's name", kRequired}},
       [](Editing& e, const json::Value& op) {
         return e.editor.expose(text(op, "name"), e.element(op, "element"),
                                text(op, "property"));
       }},
      {"add_gst_launch",
       "adds what a gst-launch-1.0 line describes; the answer's `created` says "
       "how its elements are named here",
       {{"description", Type::kText, "videotestsrc ! videoconvert ! fakesink",
         kRequired}},
       AddLaunch},
      {"auto_align",
       "nothing here: a document keeps no positions",
       {},
       [](Editing&, const json::Value&) { return Why{}; }},
  };
  return kAll;
}

// ---- the tools

Answer GetPipelineState(const Studio& studio, const json::Value&, const Stop&) {
  const doc::Session& s = studio.session;
  json::Writer w;
  w.BeginObject()
      .key("graph")
      .raw(wire::ToJson(s.graph()))
      .key("path")
      .string(s.path())
      .key("modified")
      .boolean(s.modified());
  w.key("validation");
  if (s.validation()) {
    w.raw(ValidationJson(*s.validation()));
  } else {
    w.null();
  }
  return {w.end().str()};
}

Answer EditPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop& stop) {
  const auto& all = arguments.find("operations")->items;
  if (all.empty()) return no("operations is empty");
  std::vector<std::string> created, warnings;
  const Why why = studio.session.edit([&](model::Graph& graph) -> Why {
    Editing editing{
        graph, studio.engine,
        doc::Editor(graph, studio.engine, studio.session.templates())};
    for (size_t i = 0; i < all.size(); ++i) {
      if (stop()) return "cancelled";
      if (Why bad = done(editing, all[i], i)) return bad;
    }
    for (const std::string& name : editing.created) {
      const bool reference =
          std::any_of(graph.templates().begin(), graph.templates().end(),
                      [&](const auto& t) { return t.id == name; });
      if (reference || graph.find(name)) {
        created.push_back(name);  // it was not removed again
      }
    }
    warnings = editing.warnings;
    return std::nullopt;
  });
  if (why) return no(*why);
  json::Writer w;
  w.BeginObject().key("ok").boolean(true).key("created");
  list(w, created);
  if (!warnings.empty()) {
    w.key("warnings");
    list(w, warnings);
  }
  return {w.key("graph").raw(wire::ToJson(studio.session.graph())).end().str()};
}

Answer ValidatePipeline(const Studio& studio, const json::Value&,
                        const Stop& stop) {
  if (IsEmpty(studio.session.graph())) {
    return {
        R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"};
  }
  const auto answer = studio.session.validate(engine::CancelToken(stop));
  if (auto* why = std::get_if<std::string>(&answer)) return no(*why);
  return {ValidationJson(std::get<doc::Validation>(answer))};
}

Answer OpenPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  if (auto why = studio.session.open(text(arguments, "path"))) return no(*why);
  const doc::Session& s = studio.session;
  json::Writer w;
  w.BeginObject()
      .key("path")
      .string(s.path())
      .key("modified")
      .boolean(s.modified())
      .key("graph")
      .raw(wire::ToJson(s.graph()));
  return {w.end().str()};
}

Answer SavePipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  if (auto why = studio.session.save(text(arguments, "path"),
                                     flag(arguments, "overwrite", false))) {
    return no(*why);
  }
  json::Writer w;
  return {
      w.BeginObject().key("path").string(studio.session.path()).end().str()};
}

}  // namespace gps::ai
