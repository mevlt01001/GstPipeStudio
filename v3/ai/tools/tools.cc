// tools.cc – the tools' table, a call checked against it, the schema made from
// it. See table.h.
// SPDX-License-Identifier: MIT
#include "ai/tools/tools.h"

#include <algorithm>

#include "ai/tools/table.h"

namespace gps::ai {
namespace {

using Type = Argument::Type;
using Is = json::Value::Type;

constexpr bool kRequired = true;

bool isText(const json::Value& v, bool orNull) {
  return v.type == Is::String || v.type == Is::Number || v.type == Is::Bool ||
         (orNull && v.type == Is::Null);
}

// What the argument must be, when this is not it.
std::optional<std::string> wrong(const Argument& a, const json::Value& v) {
  switch (a.type) {
    case Type::Text:
      if (!isText(v, a.nullable)) return "text";
      if (!a.oneOf.empty() && std::find(a.oneOf.begin(), a.oneOf.end(),
                                        textOf(v)) == a.oneOf.end()) {
        std::string all;
        for (const std::string& o : a.oneOf)
          all += (all.empty() ? "one of " : ", ") + o;
        return all;
      }
      return std::nullopt;
    case Type::Number:
      return v.type == Is::Number ? std::nullopt
                                  : std::optional<std::string>("a number");
    case Type::Flag:
      return v.type == Is::Bool ? std::nullopt
                                : std::optional<std::string>("true or false");
    case Type::Object: {
      bool good = v.type == Is::Object;
      for (const auto& member : v.members)
        good = good && isText(member.second, a.nullable);
      return good ? std::nullopt
                  : std::optional<std::string>(
                        "an object with a text, a number, true or false for "
                        "each name");
    }
    case Type::Json:
      return v.type == Is::Object || v.type == Is::String
                 ? std::nullopt
                 : std::optional<std::string>("an object");
    case Type::Operations:
      return v.type == Is::Array
                 ? std::nullopt
                 : std::optional<std::string>("a list of operations");
  }
  return std::nullopt;
}

// ---- the schema

void typeOf(json::Writer& w, bool text,
            bool nullable) {  // of a value that is written as text
  w.key("type");
  if (!text) {
    w.string("string");
    return;
  }
  w.beginArray().string("string").string("number").string("boolean");
  if (nullable) w.string("null");
  w.end();
}

void schema(json::Writer& w, const std::vector<Argument>& arguments);

// One field of any operation, with what it means in each: no schema per
// operation, because not every client reads one.
std::vector<Argument> fieldsOfAll() {
  struct Field {
    Argument argument;
    std::vector<std::pair<std::string, std::string>>
        meanings;  // what it says, and of which operations
  };
  std::vector<Field> fields;
  Argument op{"op", Type::Text, "what to do", kRequired};
  for (const Operation& o : operations()) {
    op.oneOf.push_back(o.name);
    for (const Argument& a : o.arguments) {
      if (a.help.empty()) continue;
      auto f = std::find_if(fields.begin(), fields.end(), [&](const Field& x) {
        return x.argument.name == a.name;
      });
      if (f == fields.end()) f = fields.insert(f, {a, {}});
      auto m = std::find_if(f->meanings.begin(), f->meanings.end(),
                            [&](const auto& x) { return x.first == a.help; });
      if (m == f->meanings.end())
        f->meanings.emplace_back(a.help, o.name);
      else
        m->second += ", " + o.name;
    }
  }
  std::vector<Argument> all{op};
  for (Field& f : fields) {
    f.argument.required = false;
    f.argument.help.clear();
    for (const auto& [help, names] : f.meanings)
      f.argument.help +=
          (f.argument.help.empty() ? "" : "; ") + names + ": " + help;
    all.push_back(f.argument);
  }
  return all;
}

void schemaOf(json::Writer& w, const Argument& a) {
  w.beginObject();
  switch (a.type) {
    case Type::Text:
      typeOf(w, a.nullable, a.nullable);
      break;
    case Type::Number:
      w.key("type").string("number");
      break;
    case Type::Flag:
      w.key("type").string("boolean");
      break;
    case Type::Object:
      w.key("type").string("object").key("additionalProperties").beginObject();
      typeOf(w, true, a.nullable);
      w.end();
      break;
    case Type::Json:
      w.key("type").string("object");
      break;
    case Type::Operations:
      w.key("type").string("array").key("items");
      schema(w, fieldsOfAll());
      break;
  }
  if (!a.oneOf.empty()) {
    w.key("enum").beginArray();
    for (const std::string& o : a.oneOf) w.string(o);
    w.end();
  }
  w.key("description").string(a.help).end();
}

void schema(json::Writer& w, const std::vector<Argument>& arguments) {
  w.beginObject().key("type").string("object").key("properties").beginObject();
  for (const Argument& a : arguments) {
    if (a.help.empty()) continue;
    w.key(a.name);
    schemaOf(w, a);
  }
  w.end().key("required").beginArray();
  for (const Argument& a : arguments)
    if (a.required) w.string(a.name);
  w.end().end();
}

}  // namespace

// ---- the table

const std::vector<Tool>& tools() {
  static const std::vector<Tool> all{
      {"get_studio_manual",
       "The manual: how pipelines are built here, every tool and every "
       "operation. Read it once.",
       {{"topic", Type::Text,
         "another guide in place of it: element-sdk, before you make a custom "
         "element; runtime-sdk, before you export a .so",
         false, false, guideTopics()}},
       false,
       getStudioManual},
      {"get_pipeline_state",
       "The document: its `graph`, the `path` of its file, whether it is "
       "`modified` since, and its last `validation` (null "
       "when it changed after that).",
       {},
       false,
       getPipelineState},
      {"edit_pipeline",
       "Changes the document: the operations are done in order, all of them or "
       "none. The answer's `created` lists the new "
       "elements' names. Call validate_pipeline afterwards.",
       {{"operations", Type::Operations, "what to do, in order", kRequired}},
       true,
       editPipeline},
      {"validate_pipeline",
       "Plays the pipeline for a moment and tells what GStreamer made of it: "
       "`status`, `message`, `errorElement`, `complete`, "
       "`diagnostics`, `pads` (for a link that works only its src pad and the "
       "caps that flowed), `missing` pads, `refused` links, and `left`: the "
       "elements no source leads to.",
       {},
       true,
       validatePipeline},
      {"probe_pipeline_metrics",
       "Plays the pipeline for real, files it writes included, and measures "
       "each element: buffers in and out since the start, and of its last "
       "moments `processingMs`, `queueMs`, `pendingMs`, `ageMs`, "
       "`dropRatePercent`; null is unknown. Two good ends: `status` `eos`, it "
       "played to its end "
       "and its files are finished; `interrupted`, it still played when the "
       "time was up, and its files are cut off there.",
       {{"durationMs", Type::Number,
         "at most how long, 200 to 60000; 1500 when not given"}},
       true,
       probePipelineMetrics},
      {"open_pipeline",
       "Opens a .conf file in place of the document, which must have no "
       "changes that are not saved.",
       {{"path", Type::Text, "the file, a full path", kRequired}},
       true,
       openPipeline},
      {"save_pipeline",
       "Saves the document as a .conf file; `gps-run <file>` runs it.",
       {{"path", Type::Text,
         "the file, a full path; when not given, the file the document is in"},
        {"overwrite", Type::Flag,
         "true: also over another file that is there"}},
       true,
       savePipeline},
      {"inspect_media",
       "What is in a media file: each stream's caps (codec, size, frame rate) "
       "and how many `buffers` it has (of video: frames). Look at the "
       "user's files before you build and at what the pipeline wrote after it. "
       "`status` `eos`: read to its end; `interrupted`: it is longer than was "
       "read.",
       {{"path", Type::Text, "the file, a full path", kRequired}},
       false,
       inspectMedia},
      {"search_elements",
       "Finds GStreamer elements among those installed here.",
       {{"query", Type::Text,
         "a part of the factory's name, its description, its class or its "
         "plugin"},
        {"role",
         Type::Text,
         "only these",
         false,
         false,
         {"source", "filter", "sink"}},
        {"caps", Type::Text,
         "only those with a pad whose caps have this text: video/x-raw, "
         "memory:NVMM"},
        {"limit", Type::Number,
         "how many to list, 1 to 200; 50 when not given"}},
       false,
       searchElements},
      {"inspect_element",
       "An element's pads (name, direction, presence, caps) and properties "
       "(kind, default, min, max, values).",
       {{"factory", Type::Text, "the factory's name", kRequired}},
       false,
       inspectElement},
      {"list_templates",
       "The saved pipelines that can be put into this one: each one's "
       "`elements` and `parameters`. Look here before you build.",
       {},
       false,
       listTemplates},
      {"inspect_template",
       "A template's open `pads` (what it can be linked by), its `parameters` "
       "and its `graph`.",
       {{"template", Type::Text, "its name", kRequired}},
       false,
       inspectTemplate},
      {"save_template",
       "Saves the document as a template, to be put into other pipelines with "
       "edit_pipeline's add_template: leave open the pads they link, "
       "expose the properties they set. The document stays as it is and is not "
       "saved by it.",
       {{"name", Type::Text, "the template's name", kRequired},
        {"overwrite", Type::Flag, "true: also in place of one that is there"}},
       true,
       saveTemplate},
      {"list_custom_plugins",
       "The custom elements made here: each one's `state` (needs-build, built, "
       "outdated, failed), whether it is `installed`, its files.",
       {},
       false,
       listCustomPlugins},
      {"scaffold_custom_plugin",
       "Makes a custom GStreamer element in C++ from its definition, for what "
       "no installed element does; or changes the definition "
       "of one that was made here. First read get_studio_manual with topic "
       "element-sdk.",
       {{"spec", Type::Json,
         "the definition: {\"id\", \"longName\", \"ports\": […], "
         "\"properties\": […]}",
         kRequired}},
       true,
       scaffoldCustomPlugin},
      {"get_custom_plugin_code",
       "The C++ source of a custom element.",
       {{"id", Type::Text, "the element's id", kRequired}},
       false,
       getCustomPluginCode},
      {"update_custom_plugin_code",
       "Writes the C++ source of a custom element; build it then.",
       {{"id", Type::Text, "the element's id", kRequired},
        {"source", Type::Text, "the whole file", kRequired}},
       true,
       updateCustomPluginCode},
      {"build_custom_plugin",
       "Compiles a custom element and installs it: `add_element` then knows "
       "its id as a factory. When it fails, `diagnostics` "
       "lists what the compiler said. It may take a minute.",
       {{"id", Type::Text, "the element's id", kRequired}},
       true,
       buildCustomPlugin},
      {"export_pipeline_so",
       "Compiles the document into a shared library (.so) that a C++ program "
       "or GStreamer loads, with a guide and an example beside it. "
       "Not needed to run a pipeline: save_pipeline does for that.",
       {{"moduleName", Type::Text, "its name: lowercase letters, digits, _",
         kRequired},
        {"outputDir", Type::Text, "the folder it goes to, a full path",
         kRequired},
        {"version", Type::Text, "0.1.0 when not given"},
        {"description", Type::Text, "one sentence"}},
       true,
       exportPipelineSo},
      {"generate_host_integration_prompt",
       "The text for whoever builds the program around an exported pipeline: "
       "its parameters, its ports, how it is loaded.",
       {{"moduleName", Type::Text, "the library's name", kRequired},
        {"targetAudience", Type::Text, "who reads it"},
        {"extraNotes", Type::Text, "what else they must know"}},
       false,
       generateHostIntegrationPrompt},
  };
  return all;
}

// ---- a call

std::optional<std::string> problem(const std::vector<Argument>& takes,
                                   const json::Value& given) {
  for (const auto& [name, value] : given.members) {
    const auto a =
        std::find_if(takes.begin(), takes.end(),
                     [&, n = name](const Argument& x) { return x.name == n; });
    if (a == takes.end()) {
      std::string all;
      for (const Argument& x : takes)
        if (!x.help.empty()) all += (all.empty() ? "" : ", ") + x.name;
      return "unknown field \"" + name + "\"; it takes " +
             (all.empty() ? "none" : all);
    }
    if (value.type == Is::Null && !a->nullable) continue;
    if (auto must = wrong(*a, value)) return name + " must be " + *must;
  }
  for (const Argument& a : takes) {
    if (a.required && !ai::given(given, a.name.c_str()))
      return a.name + " is missing";
  }
  return std::nullopt;
}

const json::Value* given(const json::Value& arguments, const char* name) {
  const json::Value* v = arguments.find(name);
  return v && v->type != Is::Null ? v : nullptr;
}

std::string textOf(const json::Value& value) {
  if (value.type == Is::Bool) return value.boolean ? "true" : "false";
  return value.text;
}

std::string text(const json::Value& arguments, const char* name) {
  const json::Value* v = given(arguments, name);
  return v ? textOf(*v) : "";
}

double number(const json::Value& arguments, const char* name,
              double otherwise) {
  const json::Value* v = given(arguments, name);
  return v ? v->number : otherwise;
}

bool flag(const json::Value& arguments, const char* name, bool otherwise) {
  const json::Value* v = given(arguments, name);
  return v ? v->boolean : otherwise;
}

// ---- what a client is told

std::string toolList() {
  json::Writer w;
  w.beginObject().key("tools").beginArray();
  for (const Tool& t : tools()) {
    w.beginObject()
        .key("name")
        .string(t.name)
        .key("description")
        .string(t.help)
        .key("inputSchema");
    schema(w, t.arguments);
    if (!t.changes)
      w.key("annotations")
          .beginObject()
          .key("readOnlyHint")
          .boolean(true)
          .end();
    w.end();
  }
  return w.end().end().str();
}

std::string fieldsFor(const std::vector<Argument>& takes) {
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
