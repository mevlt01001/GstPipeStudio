// editops.cc – see editops.h.
// SPDX-License-Identifier: MIT
#include "doc/editops/editops.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "calls/calls.h"
#include "doc/conffile/conffile.h"
#include "doc/editrules/editrules.h"
#include "doc/importing/importing.h"
#include "doc/remedy/remedy.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "engine/policy/policy.h"
#include "json/json.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::doc {

// One edit_pipeline call at work.
struct Editing {
  model::Graph& graph;
  engine::Engine& engine;
  const std::function<bool()>& stop;
  Editor editor;
  std::map<std::string, std::string> called =
      {};  // by the id a new element was given in this call: its name
  std::vector<std::string> created = {}, warnings = {};

  std::string Element(const json::Value& operation, const char* field) const {
    const std::string name = calls::Text(operation, field);
    const auto it = called.find(name);
    return it == called.end() ? name : it->second;
  }
};

namespace {

using calls::Argument;
using calls::Flag;
using calls::Given;
using calls::Problem;
using calls::Text;
using calls::TextOf;
using Type = Argument::Type;

constexpr bool kRequired = true;

// ---- the operations

Why Clear(Editing& e, const json::Value&) {
  e.graph = model::Graph{};
  e.called.clear();
  return std::nullopt;
}

using Added = std::variant<Editor::Added, std::string>;

Values PropertiesOf(const json::Value& op, const char* field) {
  Values properties;
  if (const json::Value* all = Given(op, field)) {
    for (const auto& [name, value] : all->members) {
      if (value.type != json::Value::Type::kNull) {
        properties[name] = TextOf(value);
      }
    }
  }
  return properties;
}

Why Named(Editing& e, const json::Value& op, const Added& added) {
  if (auto* why = std::get_if<std::string>(&added)) return *why;
  const std::vector<std::string>& names = std::get<Editor::Added>(added).names;
  e.created.insert(e.created.end(), names.begin(), names.end());
  for (const char* field : {"alias", "id"}) {
    if (Given(op, field) && !names.empty()) {
      e.called[Text(op, field)] = names[0];
    }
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
  const Values properties = PropertiesOf(op, "props");
  for (const auto& p : properties) {
    if (auto why = PadPropertyProblem(p.first)) return why;
  }
  return Named(e, op, e.editor.Add(Text(op, "factory"), properties));
}
Why AddAfter(Editing& e, const json::Value& op) {
  const Values properties = PropertiesOf(op, "props");
  for (const auto& p : properties) {
    if (auto why = PadPropertyProblem(p.first)) return why;
  }
  return Named(e, op,
               e.editor.AddAfter(Text(op, "factory"), properties,
                                 e.Element(op, "element"), Text(op, "srcPad"),
                                 Flag(op, "beforeCaps", false)));
}
Why Duplicate(Editing& e, const json::Value& op) {
  std::set<std::string> boxes;
  std::istringstream names(Text(op, "element"));
  for (std::string name; std::getline(names, name, ',');) {
    name.erase(0, name.find_first_not_of(' '));
    name.erase(name.find_last_not_of(' ') + 1);
    const auto it = e.called.find(name);
    boxes.insert(it == e.called.end() ? name : it->second);
  }
  return Named(e, op, e.editor.Duplicate(boxes));
}
Why AddPart(Editing& e, const json::Value& op) {
  const auto part = ReadConf(Text(op, "text"));
  if (const auto* why = std::get_if<ConfError>(&part)) return why->text();
  return Named(e, op, e.editor.Append(std::get<model::Graph>(part)));
}
Why AddTemplate(Editing& e, const json::Value& op) {
  return Named(
      e, op,
      e.editor.AddTemplate(Text(op, "template"), PropertiesOf(op, "props")));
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
  const json::Value* several = Given(op, "properties");
  const json::Value* value = op.Find("value");
  const std::string property = Text(op, "property");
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
  return e.editor.SetProperties(e.Element(op, "element"), values);
}

Why AddLaunch(Editing& e, const json::Value& op) {
  const auto answer =
      e.engine.Import(Text(op, "description"), engine::policy::kStudioProbeMs,
                      engine::CancelToken(e.stop));
  if (auto* why = std::get_if<std::string>(&answer)) return *why;
  const auto& imported = std::get<model::Imported>(answer);
  if (auto missing = model::CheckInstalled(imported)) return missing->message;
  if (auto why = Named(e, op, e.editor.Append(GraphOf(imported)))) return why;
  e.warnings.insert(e.warnings.end(), imported.warnings.begin(),
                    imported.warnings.end());
  return std::nullopt;
}

const Operation* OperationNamed(const std::string& name) {
  for (const Operation& o : Operations()) {
    if (o.name == name) return &o;
  }
  return nullptr;
}

Why Done(Editing& editing, const json::Value& op, size_t number) {
  const std::string where = "op[" + std::to_string(number) + "] ";
  if (op.type != json::Value::Type::kObject) return where + "is no object";
  const std::string name = Text(op, "op");
  const Operation* operation = OperationNamed(name);
  if (!operation) {
    std::string all;
    for (const Operation& o : Operations()) {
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
  Why why = Problem(operation->arguments, fields);
  if (!why) why = operation->run(editing, fields);
  return why ? Why(where + name + ": " + *why) : std::nullopt;
}

}  // namespace

const std::vector<Operation>& Operations() {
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
      {"clear", "empties the document", {}, Clear},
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
      {"add_after",
       "adds an element behind another one and links them; behind a linked pad "
       "it goes in between",
       {{"factory", Type::kText, "which element: the factory's name",
         kRequired},
        kElement,
        {"srcPad", Type::kText,
         "the src pad it goes behind; not needed when it has only one"},
        {"beforeCaps", Type::kFlag,
         "true: caps on the link go behind it, as it is to make what they ask "
         "for; otherwise they stay before it"},
        {"id", Type::kText, "what later operations of this call name it by"},
        {"props", Type::kObject, "its properties, {name: value}"}},
       AddAfter},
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
      {"duplicate_element",
       "adds another one with the same properties; it is not linked. Of "
       "several, the links between them come too",
       {{"element", Type::kText,
         "the element's name, or the id it got in this call; several with a "
         "comma between them",
         kRequired},
        {"id", Type::kText,
         "what later operations of this call name the first new one by"}},
       Duplicate},
      {"add_part",
       "adds the elements and links of a .conf text (gps-edit part gives one), "
       "under new names",
       {{"text", Type::kText, "the .conf text", kRequired}},
       AddPart},
      {"remove_element",
       "removes it with its links; with `autoHeal` (true when not given) what "
       "it stood between is linked",
       {kElement,
        {"autoHeal", Type::kFlag,
         "link what it stood between; true when not given"}},
       [](Editing& e, const json::Value& op) {
         return e.editor.Remove(e.Element(op, "element"),
                                Flag(op, "autoHeal", true));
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
         return e.editor.Connect({e.Element(op, "src"), Text(op, "srcPad"),
                                  e.Element(op, "sink"), Text(op, "sinkPad")},
                                 Text(op, "caps"),
                                 PropertiesOf(op, "sinkPadProps"));
       }},
      {"disconnect",
       "removes a link; a Request pad goes with it",
       {kSrc, kLinkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.Disconnect(e.Element(op, "src"), Text(op, "srcPad"));
       }},
      {"set_link_caps",
       "sets what a link must carry",
       {kSrc,
        {"caps", Type::kText,
         "the caps, video/x-raw,format=RGBA,width=1280; empty: anything",
         kRequired},
        kLinkedPad},
       [](Editing& e, const json::Value& op) {
         return e.editor.SetCaps(e.Element(op, "src"), Text(op, "srcPad"),
                                 Text(op, "caps"));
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
             e.Element(op, "src"), Text(op, "srcPad"),
             ChangesIn(*op.Find("sinkPadProps")));
       }},
      {"expose_param",
       "makes a property a run-time parameter: `gps-run <file> <name>=<value>`",
       {{"name", Type::kText, "the parameter's name", kRequired},
        kElement,
        {"property", Type::kText, "the property's name", kRequired}},
       [](Editing& e, const json::Value& op) {
         return e.editor.Expose(Text(op, "name"), e.Element(op, "element"),
                                Text(op, "property"));
       }},
      {"remove_param",
       "takes a run-time parameter back; the property keeps its value",
       {{"name", Type::kText, "the parameter's name", kRequired}},
       [](Editing& e, const json::Value& op) {
         return e.editor.Unexpose(Text(op, "name"));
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

std::string OperationsJson() {
  json::Writer w;
  w.BeginObject().Key("operations").BeginArray();
  for (const Operation& o : Operations()) {
    w.BeginObject().Key("name").String(o.name).Key("help").String(o.help);
    w.Key("fields").BeginArray();
    for (const calls::Argument& a : o.arguments) {
      if (a.help.empty()) continue;  // taken, nobody is told
      w.BeginObject()
          .Key("name")
          .String(a.name)
          .Key("help")
          .String(a.help)
          .Key("required")
          .Boolean(a.required)
          .End();
    }
    w.End().End();
  }
  return w.End().End().str();
}

void Write(json::Writer& w, const Edited& edited) {
  w.Key("created").BeginArray();
  for (const std::string& name : edited.created) w.String(name);
  w.End();
  if (edited.warnings.empty()) return;
  w.Key("warnings").BeginArray();
  for (const std::string& warning : edited.warnings) w.String(warning);
  w.End();
}

void Write(json::Writer& w, const Remedy& remedy) {
  if (const auto* set = std::get_if<SetTo>(&remedy)) {
    w.BeginObject().Key("op").String("set_property");
    w.Key("element").String(set->element).Key("property").String(set->property);
    w.Key("value").String(set->value).End();
    return;
  }
  const auto put = [&w](const std::string& factory, const model::SrcPadKey& pad,
                        bool before_caps) {
    w.BeginObject().Key("op").String("add_after");
    w.Key("factory").String(factory).Key("element").String(pad.element);
    w.Key("srcPad").String(model::PadText(pad));
    if (before_caps) w.Key("beforeCaps").Boolean(true);
    w.End();
  };
  if (const auto* one = std::get_if<PutBehind>(&remedy)) {
    put(one->factory, one->pad, one->before_caps);
  } else if (const auto* each = std::get_if<PutEach>(&remedy)) {
    for (const model::SrcPadKey& pad : each->pads) {
      put(each->factory, pad, false);
    }
  }
}

std::variant<Edited, std::string> Apply(model::Graph& graph,
                                        engine::Engine& engine,
                                        TemplateSource templates,
                                        const json::Value& operations,
                                        const std::function<bool()>& stop) {
  if (operations.items.empty()) return "operations is empty";
  Editing editing{graph, engine, stop,
                  Editor(graph, engine, std::move(templates))};
  for (size_t i = 0; i < operations.items.size(); ++i) {
    if (stop()) return "cancelled";
    if (Why bad = Done(editing, operations.items[i], i)) return *bad;
  }
  Edited edited{{}, editing.warnings};
  for (const std::string& name : editing.created) {
    const bool reference =
        std::any_of(graph.templates().begin(), graph.templates().end(),
                    [&](const auto& t) { return t.id == name; });
    if (reference || graph.Find(name)) {
      edited.created.push_back(name);  // it was not removed again
    }
  }
  return edited;
}

}  // namespace gps::doc
