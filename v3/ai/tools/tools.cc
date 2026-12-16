// tools.cc – the tools' table, a call checked against it, the schema made from
// it. See table.h.
// SPDX-License-Identifier: MIT
#include "ai/tools/tools.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ai/tools/table.h"
#include "json/json.h"

namespace gps::ai {
namespace {

using Type = Argument::Type;
using Is = json::Value::Type;

constexpr bool kRequired = true;

bool IsText(const json::Value& v, bool or_null) {
  return v.type == Is::kString || v.type == Is::kNumber ||
         v.type == Is::kBool || (or_null && v.type == Is::kNull);
}

// What the argument must be, when this is not it.
std::optional<std::string> Wrong(const Argument& a, const json::Value& v) {
  switch (a.type) {
    case Type::kText:
      if (!IsText(v, a.nullable)) return "text";
      if (!a.one_of.empty() && std::find(a.one_of.begin(), a.one_of.end(),
                                         TextOf(v)) == a.one_of.end()) {
        std::string all;
        for (const std::string& o : a.one_of) {
          all += (all.empty() ? "one of " : ", ") + o;
        }
        return all;
      }
      return std::nullopt;
    case Type::kNumber:
      return v.type == Is::kNumber ? std::nullopt
                                   : std::optional<std::string>("a number");
    case Type::kFlag:
      return v.type == Is::kBool ? std::nullopt
                                 : std::optional<std::string>("true or false");
    case Type::kObject: {
      bool good = v.type == Is::kObject;
      for (const auto& member : v.members) {
        good = good && IsText(member.second, a.nullable);
      }
      return good ? std::nullopt
                  : std::optional<std::string>(
                        "an object with a text, a number, true or false for "
                        "each name");
    }
    case Type::kJson:
      return v.type == Is::kObject || v.type == Is::kString
                 ? std::nullopt
                 : std::optional<std::string>("an object");
    case Type::kOperations:
      return v.type == Is::kArray
                 ? std::nullopt
                 : std::optional<std::string>("a list of operations");
  }
  return std::nullopt;
}

// ---- the schema

void TypeOf(json::Writer& w, bool text,
            bool nullable) {  // of a value that is written as text
  w.Key("type");
  if (!text) {
    w.String("string");
    return;
  }
  w.BeginArray().String("string").String("number").String("boolean");
  if (nullable) w.String("null");
  w.End();
}

void Schema(json::Writer& w, const std::vector<Argument>& arguments);

// One field of any operation, with what it means in each: no schema per
// operation, because not every client reads one.
std::vector<Argument> FieldsOfAll() {
  struct Field {
    Argument argument;
    std::vector<std::pair<std::string, std::string>>
        meanings;  // what it says, and of which operations
  };
  std::vector<Field> fields;
  Argument op{"op", Type::kText, "what to do", kRequired};
  for (const Operation& o : Operations()) {
    op.one_of.push_back(o.name);
    for (const Argument& a : o.arguments) {
      if (a.help.empty()) continue;
      auto f = std::find_if(fields.begin(), fields.end(), [&](const Field& x) {
        return x.argument.name == a.name;
      });
      if (f == fields.end()) f = fields.insert(f, {a, {}});
      auto m = std::find_if(f->meanings.begin(), f->meanings.end(),
                            [&](const auto& x) { return x.first == a.help; });
      if (m == f->meanings.end()) {
        f->meanings.emplace_back(a.help, o.name);
      } else {
        m->second += ", " + o.name;
      }
    }
  }
  std::vector<Argument> all{op};
  for (Field& f : fields) {
    f.argument.required = false;
    f.argument.help.clear();
    for (const auto& [help, names] : f.meanings) {
      f.argument.help +=
          (f.argument.help.empty() ? "" : "; ") + names + ": " + help;
    }
    all.push_back(f.argument);
  }
  return all;
}

void SchemaOf(json::Writer& w, const Argument& a) {
  w.BeginObject();
  switch (a.type) {
    case Type::kText:
      TypeOf(w, a.nullable, a.nullable);
      break;
    case Type::kNumber:
      w.Key("type").String("number");
      break;
    case Type::kFlag:
      w.Key("type").String("boolean");
      break;
    case Type::kObject:
      w.Key("type").String("object").Key("additionalProperties").BeginObject();
      TypeOf(w, true, a.nullable);
      w.End();
      break;
    case Type::kJson:
      w.Key("type").String("object");
      break;
    case Type::kOperations:
      w.Key("type").String("array").Key("items");
      Schema(w, FieldsOfAll());
      break;
  }
  if (!a.one_of.empty()) {
    w.Key("enum").BeginArray();
    for (const std::string& o : a.one_of) w.String(o);
    w.End();
  }
  w.Key("description").String(a.help).End();
}

void Schema(json::Writer& w, const std::vector<Argument>& arguments) {
  w.BeginObject().Key("type").String("object").Key("properties").BeginObject();
  for (const Argument& a : arguments) {
    if (a.help.empty()) continue;
    w.Key(a.name);
    SchemaOf(w, a);
  }
  w.End().Key("required").BeginArray();
  for (const Argument& a : arguments) {
    if (a.required) w.String(a.name);
  }
  w.End().End();
}

}  // namespace

// ---- the table

const std::vector<Tool>& Tools() {
  static const std::vector<Tool> kAll{
      {"get_studio_manual",
       "The manual: how pipelines are built here, every tool and every "
       "operation. Read it once.",
       {{"topic", Type::kText,
         "another guide in place of it: element-sdk, before you make a custom "
         "element; runtime-sdk, before you export a .so",
         false, false, GuideTopics()}},
       false,
       GetStudioManual},
      {"get_pipeline_state",
       "The document: its `graph`, the `path` of its file, whether it is "
       "`modified` since, and its last `validation` (null "
       "when it changed after that).",
       {},
       false,
       GetPipelineState},
      {"edit_pipeline",
       "Changes the document: the operations are done in order, all of them or "
       "none. The answer's `created` lists the new "
       "elements' names. Call validate_pipeline afterwards.",
       {{"operations", Type::kOperations, "what to do, in order", kRequired}},
       true,
       EditPipeline},
      {"validate_pipeline",
       "Plays the pipeline for a moment and tells what GStreamer made of it: "
       "`status`, `message`, `errorElement`, `complete`, "
       "`diagnostics`, `pads` (for a link that works only its src pad and the "
       "caps that flowed), `missing` pads, `refused` links, and `left`: the "
       "elements no source leads to.",
       {},
       true,
       ValidatePipeline},
      {"probe_pipeline_metrics",
       "Plays the pipeline for real, files it writes included, and measures "
       "each element: buffers in and out since the start, and of its last "
       "moments `processingMs`, `queueMs`, `pendingMs`, `ageMs`, "
       "`dropRatePercent`; null is unknown. Two good ends: `status` `eos`, it "
       "played to its end "
       "and its files are finished; `interrupted`, it still played when the "
       "time was up, and its files are cut off there.",
       {{"durationMs", Type::kNumber,
         "at most how long, 200 to 60000; 1500 when not given"}},
       true,
       ProbePipelineMetrics},
      {"open_pipeline",
       "Opens a .conf file in place of the document, which must have no "
       "changes that are not saved.",
       {{"path", Type::kText, "the file, a full path", kRequired}},
       true,
       OpenPipeline},
      {"save_pipeline",
       "Saves the document as a .conf file; `gps-run <file>` runs it.",
       {{"path", Type::kText,
         "the file, a full path; when not given, the file the document is in"},
        {"overwrite", Type::kFlag,
         "true: also over another file that is there"}},
       true,
       SavePipeline},
      {"inspect_media",
       "What is in a media file: each stream's caps (codec, size, frame rate) "
       "and how many `buffers` it has (of video: frames). Look at the "
       "user's files before you build and at what the pipeline wrote after it. "
       "`status` `eos`: read to its end; `interrupted`: it is longer than was "
       "read.",
       {{"path", Type::kText, "the file, a full path", kRequired}},
       false,
       InspectMedia},
      {"search_elements",
       "Finds GStreamer elements among those installed here.",
       {{"query", Type::kText,
         "a part of the factory's name, its description, its class or its "
         "plugin"},
        {"role",
         Type::kText,
         "only these",
         false,
         false,
         {"source", "filter", "sink"}},
        {"caps", Type::kText,
         "only those with a pad whose caps have this text: video/x-raw, "
         "memory:NVMM"},
        {"limit", Type::kNumber,
         "how many to list, 1 to 200; 50 when not given"}},
       false,
       SearchElements},
      {"inspect_element",
       "An element's pads (name, direction, presence, caps) and properties "
       "(kind, default, min, max, values).",
       {{"factory", Type::kText, "the factory's name", kRequired}},
       false,
       InspectElement},
      {"list_templates",
       "The saved pipelines that can be put into this one: each one's "
       "`elements` and `parameters`. Look here before you build.",
       {},
       false,
       ListTemplates},
      {"inspect_template",
       "A template's open `pads` (what it can be linked by), its `parameters` "
       "and its `graph`.",
       {{"template", Type::kText, "its name", kRequired}},
       false,
       InspectTemplate},
      {"save_template",
       "Saves the document as a template, to be put into other pipelines with "
       "edit_pipeline's add_template: leave open the pads they link, "
       "expose the properties they set. The document stays as it is and is not "
       "saved by it.",
       {{"name", Type::kText, "the template's name", kRequired},
        {"overwrite", Type::kFlag, "true: also in place of one that is there"}},
       true,
       SaveTemplate},
      {"list_custom_plugins",
       "The custom elements made here: each one's `state` (needs-build, built, "
       "outdated, failed), whether it is `installed`, its files.",
       {},
       false,
       ListCustomPlugins},
      {"scaffold_custom_plugin",
       "Makes a custom GStreamer element in C++ from its definition, for what "
       "no installed element does; or changes the definition "
       "of one that was made here. First read get_studio_manual with topic "
       "element-sdk.",
       {{"spec", Type::kJson,
         "the definition: {\"id\", \"longName\", \"ports\": […], "
         "\"properties\": […]}",
         kRequired}},
       true,
       ScaffoldCustomPlugin},
      {"get_custom_plugin_code",
       "The C++ source of a custom element.",
       {{"id", Type::kText, "the element's id", kRequired}},
       false,
       GetCustomPluginCode},
      {"update_custom_plugin_code",
       "Writes the C++ source of a custom element; build it then.",
       {{"id", Type::kText, "the element's id", kRequired},
        {"source", Type::kText, "the whole file", kRequired}},
       true,
       UpdateCustomPluginCode},
      {"build_custom_plugin",
       "Compiles a custom element and installs it: `add_element` then knows "
       "its id as a factory. When it fails, `diagnostics` "
       "lists what the compiler said. It may take a minute.",
       {{"id", Type::kText, "the element's id", kRequired}},
       true,
       BuildCustomPlugin},
      {"export_pipeline_so",
       "Compiles the document into a shared library (.so) that a C++ program "
       "or GStreamer loads, with a guide and an example beside it. "
       "Not needed to run a pipeline: save_pipeline does for that.",
       {{"moduleName", Type::kText, "its name: lowercase letters, digits, _",
         kRequired},
        {"outputDir", Type::kText, "the folder it goes to, a full path",
         kRequired},
        {"version", Type::kText, "0.1.0 when not given"},
        {"description", Type::kText, "one sentence"}},
       true,
       ExportPipelineSo},
      {"generate_host_integration_prompt",
       "The text for whoever builds the program around an exported pipeline: "
       "its parameters, its ports, how it is loaded.",
       {{"moduleName", Type::kText, "the library's name", kRequired},
        {"targetAudience", Type::kText, "who reads it"},
        {"extraNotes", Type::kText, "what else they must know"}},
       false,
       GenerateHostIntegrationPrompt},
  };
  return kAll;
}

// ---- a call

std::optional<std::string> Problem(const std::vector<Argument>& takes,
                                   const json::Value& given) {
  for (const auto& [name, value] : given.members) {
    const auto a =
        std::find_if(takes.begin(), takes.end(),
                     [&, n = name](const Argument& x) { return x.name == n; });
    if (a == takes.end()) {
      std::string all;
      for (const Argument& x : takes) {
        if (!x.help.empty()) all += (all.empty() ? "" : ", ") + x.name;
      }
      return "unknown field \"" + name + "\"; it takes " +
             (all.empty() ? "none" : all);
    }
    if (value.type == Is::kNull && !a->nullable) continue;
    if (auto must = Wrong(*a, value)) return name + " must be " + *must;
  }
  for (const Argument& a : takes) {
    if (a.required && !ai::Given(given, a.name.c_str())) {
      return a.name + " is missing";
    }
  }
  return std::nullopt;
}

const json::Value* Given(const json::Value& arguments, const char* name) {
  const json::Value* v = arguments.Find(name);
  return v && v->type != Is::kNull ? v : nullptr;
}

std::string TextOf(const json::Value& value) {
  if (value.type == Is::kBool) return value.boolean ? "true" : "false";
  return value.text;
}

std::string Text(const json::Value& arguments, const char* name) {
  const json::Value* v = Given(arguments, name);
  return v ? TextOf(*v) : "";
}

double Number(const json::Value& arguments, const char* name,
              double otherwise) {
  const json::Value* v = Given(arguments, name);
  return v ? v->number : otherwise;
}

bool Flag(const json::Value& arguments, const char* name, bool otherwise) {
  const json::Value* v = Given(arguments, name);
  return v ? v->boolean : otherwise;
}

// ---- what a client is told

std::string ToolList() {
  json::Writer w;
  w.BeginObject().Key("tools").BeginArray();
  for (const Tool& t : Tools()) {
    w.BeginObject()
        .Key("name")
        .String(t.name)
        .Key("description")
        .String(t.help)
        .Key("inputSchema");
    Schema(w, t.arguments);
    if (!t.changes) {
      w.Key("annotations")
          .BeginObject()
          .Key("readOnlyHint")
          .Boolean(true)
          .End();
    }
    w.End();
  }
  return w.End().End().str();
}

std::string FieldsFor(const std::vector<Argument>& takes) {
  std::string needed, others;
  for (const Argument& a : takes) {
    if (a.help.empty()) continue;
    std::string& to = a.required ? needed : others;
    to += (to.empty() ? "`" : ", `") + a.name + "`";
  }
  if (needed.empty() && others.empty()) return "—";
  if (others.empty()) return needed;
  return (needed.empty() ? "" : needed + "; ") + "optional " + others;
}

}  // namespace gps::ai
