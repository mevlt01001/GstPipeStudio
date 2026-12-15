// pipeline.cc – the tools of the document: edit, validate, open, save. See
// table.h.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <map>
#include <utility>

#include "ai/tools/table.h"
#include "doc/editrules/editrules.h"
#include "doc/importing/importing.h"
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
constexpr long kImportProbeMs =
    1000;  // add_gst_launch plays what it adds, to find pads that come later

Answer no(const std::string& why) { return {why, false}; }

bool isEmpty(const model::Graph& g) {
  return g.elements().empty() && g.templates().empty();
}

void list(json::Writer& w, const std::vector<std::string>& all) {
  w.beginArray();
  for (const std::string& s : all) w.string(s);
  w.end();
}

std::string validationJson(const doc::Validation& v) {
  return wire::toJson(wire::Validation{v.report, v.left});
}

// ---- the operations

Why clear(Editing& e, const json::Value&) {
  e.graph = model::Graph{};
  e.called.clear();
  return std::nullopt;
}

using Added = std::variant<doc::Editor::Added, std::string>;

doc::Values propertiesOf(const json::Value& op, const char* field) {
  doc::Values properties;
  if (const json::Value* all = given(op, field)) {
    for (const auto& [name, value] : all->members) {
      if (value.type != json::Value::Type::Null)
        properties[name] = textOf(value);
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
Why padPropertyProblem(const std::string& property) {
  if (property.find("::") == std::string::npos) return std::nullopt;
  return property +
         " is a property of a pad, not of the element: give it as sinkPadProps "
         "{\"" +
         property.substr(property.find("::") + 2) +
         "\": ..} to connect, or to set_sink_pad_props when it is linked";
}

Why addElement(Editing& e, const json::Value& op) {
  const doc::Values properties = propertiesOf(op, "props");
  for (const auto& p : properties) {
    if (auto why = padPropertyProblem(p.first)) return why;
  }
  return named(e, op, e.editor.add(text(op, "factory"), properties));
}
Why addTemplate(Editing& e, const json::Value& op) {
  return named(
      e, op,
      e.editor.addTemplate(text(op, "template"), propertiesOf(op, "props")));
}

using Changes =
    std::map<std::string, std::optional<std::string>>;  // nullopt: the default

std::optional<std::string> changeTo(const json::Value& v) {
  return v.type == json::Value::Type::Null
             ? std::nullopt
             : std::optional<std::string>(textOf(v));
}
Changes changesIn(const json::Value& object) {
  Changes out;
  for (const auto& [name, v] : object.members) out[name] = changeTo(v);
  return out;
}

Why setProperty(Editing& e, const json::Value& op) {
  const json::Value* several = given(op, "properties");
  const json::Value* value = op.find("value");
  const std::string property = text(op, "property");
  if (several ? value || !property.empty() : property.empty())
    return "give either property and value, or properties";
  if (!several && !value)
    return "value is missing; null is the property's default";
  const Changes values =
      several ? changesIn(*several) : Changes{{property, changeTo(*value)}};
  for (const auto& v : values) {
    if (auto why = padPropertyProblem(v.first)) return why;
  }
  return e.editor.setProperties(e.element(op, "element"), values);
}

Why addLaunch(Editing& e, const json::Value& op) {
  const auto answer = e.engine.import(text(op, "description"), kImportProbeMs);
  if (auto* why = std::get_if<std::string>(&answer)) return *why;
  const auto& imported = std::get<model::Imported>(answer);
  for (const std::string& name : e.editor.append(doc::graphOf(imported)).names)
    e.created.push_back(name);
  e.warnings.insert(e.warnings.end(), imported.warnings.begin(),
                    imported.warnings.end());
  return std::nullopt;
}

const Operation* operationNamed(const std::string& name) {
  for (const Operation& o : operations()) {
    if (o.name == name) return &o;
  }
  return nullptr;
}

Why done(Editing& editing, const json::Value& op, size_t number) {
  const std::string where = "op[" + std::to_string(number) + "] ";
  if (op.type != json::Value::Type::Object) return where + "is no object";
  const std::string name = text(op, "op");
  const Operation* operation = operationNamed(name);
  if (!operation) {
    std::string all;
    for (const Operation& o : operations())
      all += (all.empty() ? "" : ", ") + o.name;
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
  static const Argument element{
      "element", Type::Text,
      "the element's name, or the id it got in this call", kRequired};
  static const Argument src{"src", Type::Text,
                            "the element the link comes from", kRequired};
  static const Argument srcPad{"srcPad", Type::Text,
                               "its src pad; not needed when it has only one"};
  static const Argument linkedPad{"srcPad", Type::Text,
                                  "the pad the link comes from; not needed "
                                  "when the element has only one link out"};
  static const std::vector<Operation> all{
      {"clear", "empties the document", {}, clear},
      {"add_element",
       "adds an element; with an `id`, later operations of the same call can "
       "name it by that",
       {{"factory", Type::Text, "which element: the factory's name", kRequired},
        {"id", Type::Text, "what later operations of this call name it by"},
        {"props", Type::Object, "its properties, {name: value}"},
        {"alias", Type::Text},
        {"x", Type::Number},
        {"y", Type::Number}},
       addElement},
      {"add_template",
       "adds a saved pipeline as one element; set its parameters in `props`, "
       "link it as any other",
       {{"template", Type::Text, "its name in list_templates", kRequired},
        {"id", Type::Text, "what later operations of this call name it by"},
        {"props", Type::Object, "its parameters, {name: value}"},
        {"alias", Type::Text},
        {"x", Type::Number},
        {"y", Type::Number}},
       addTemplate},
      {"remove_element",
       "removes it with its links; with `autoHeal` (true when not given) what "
       "it stood between is linked",
       {element,
        {"autoHeal", Type::Flag,
         "link what it stood between; true when not given"}},
       [](Editing& e, const json::Value& op) {
         return e.editor.remove(e.element(op, "element"),
                                flag(op, "autoHeal", true));
       }},
      {"set_property",
       "sets one property (`property`, `value`) or several (`properties`); "
       "null is the default",
       {element,
        {"property", Type::Text, "the property's name"},
        {"value", Type::Text, "its value; null: the default", false, true},
        {"properties", Type::Object,
         "several, {name: value}, in place of property and value", false,
         true}},
       setProperty},
      {"connect",
       "links two elements; a Request pad is asked for by it",
       {src,
        {"sink", Type::Text, "the element it goes to", kRequired},
        srcPad,
        {"sinkPad", Type::Text,
         "the sink pad of the other element; not needed when it has only one"},
        {"caps", Type::Text,
         "what the link must carry: video/x-raw,width=1280"},
        {"sinkPadProps", Type::Object,
         "properties of the sink pad, {name: value}: where compositor puts "
         "this picture, {\"xpos\": 640}",
         false, true}},
       [](Editing& e, const json::Value& op) {
         return e.editor.connect({e.element(op, "src"), text(op, "srcPad"),
                                  e.element(op, "sink"), text(op, "sinkPad")},
                                 text(op, "caps"),
                                 propertiesOf(op, "sinkPadProps"));
       }},
      {"disconnect",
       "removes a link; a Request pad goes with it",
       {src, linkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.disconnect(e.element(op, "src"), text(op, "srcPad"));
       }},
      {"set_link_caps",
       "sets what a link must carry",
       {src,
        {"caps", Type::Text,
         "the caps, video/x-raw,format=RGBA,width=1280; empty: anything",
         kRequired},
        linkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.setCaps(e.element(op, "src"), text(op, "srcPad"),
                                 text(op, "caps"));
       }},
      {"set_sink_pad_props",
       "sets properties of the sink pad a link goes to (compositor's `xpos`, "
       "`ypos`, `alpha`); null is the default",
       {src,
        {"sinkPadProps", Type::Object,
         "properties of the sink pad, {name: value}: where compositor puts "
         "this picture, {\"xpos\": 640}",
         kRequired, true},
        linkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.setSinkPadProperties(
             e.element(op, "src"), text(op, "srcPad"),
             changesIn(*op.find("sinkPadProps")));
       }},
      {"expose_param",
       "makes a property a run-time parameter: `gps-run <file> <name>=<value>`",
       {{"name", Type::Text, "the parameter's name", kRequired},
        element,
        {"property", Type::Text, "the property's name", kRequired}},
       [](Editing& e, const json::Value& op) {
         return e.editor.expose(text(op, "name"), e.element(op, "element"),
                                text(op, "property"));
       }},
      {"add_gst_launch",
       "adds what a gst-launch-1.0 line describes; the answer's `created` says "
       "how its elements are named here",
       {{"description", Type::Text, "videotestsrc ! videoconvert ! fakesink",
         kRequired}},
       addLaunch},
      {"auto_align",
       "nothing here: a document keeps no positions",
       {},
       [](Editing&, const json::Value&) { return Why{}; }},
  };
  return all;
}

// ---- the tools

Answer getPipelineState(const Studio& studio, const json::Value&, const Stop&) {
  const doc::Session& s = studio.session;
  json::Writer w;
  w.beginObject()
      .key("graph")
      .raw(wire::toJson(s.graph()))
      .key("path")
      .string(s.path())
      .key("modified")
      .boolean(s.modified());
  w.key("validation");
  if (s.validation())
    w.raw(validationJson(*s.validation()));
  else
    w.null();
  return {w.end().str()};
}

Answer editPipeline(const Studio& studio, const json::Value& arguments,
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
      if (reference || graph.find(name))
        created.push_back(name);  // it was not removed again
    }
    warnings = editing.warnings;
    return std::nullopt;
  });
  if (why) return no(*why);
  json::Writer w;
  w.beginObject().key("ok").boolean(true).key("created");
  list(w, created);
  if (!warnings.empty()) {
    w.key("warnings");
    list(w, warnings);
  }
  return {w.key("graph").raw(wire::toJson(studio.session.graph())).end().str()};
}

Answer validatePipeline(const Studio& studio, const json::Value&,
                        const Stop& stop) {
  if (isEmpty(studio.session.graph()))
    return {
        R"({"status":"empty","message":"Pipeline is empty","complete":false,"diagnostics":[],"pads":[]})"};
  const auto answer = studio.session.validate(engine::CancelToken(stop));
  if (auto* why = std::get_if<std::string>(&answer)) return no(*why);
  return {validationJson(std::get<doc::Validation>(answer))};
}

Answer openPipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  if (auto why = studio.session.open(text(arguments, "path"))) return no(*why);
  const doc::Session& s = studio.session;
  json::Writer w;
  w.beginObject()
      .key("path")
      .string(s.path())
      .key("modified")
      .boolean(s.modified())
      .key("graph")
      .raw(wire::toJson(s.graph()));
  return {w.end().str()};
}

Answer savePipeline(const Studio& studio, const json::Value& arguments,
                    const Stop&) {
  if (auto why = studio.session.save(text(arguments, "path"),
                                     flag(arguments, "overwrite", false)))
    return no(*why);
  json::Writer w;
  return {
      w.beginObject().key("path").string(studio.session.path()).end().str()};
}

}  // namespace gps::ai
