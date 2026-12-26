// manual.cc – the manual, the resources and the prompts. See table.h.
// SPDX-License-Identifier: MIT
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "json/json.h"

namespace gps::ai {
namespace {

// The part a client gets at the start of every session: only what holds for
// every request. What one kind of work needs is a topic of its own.
const char* const kBriefing = R"(# GstPipeStudio

You build, check and measure GStreamer and NVIDIA DeepStream pipelines with these tools.

## What you work on
One document; `get_pipeline_state` tells `where` it is.
- **In the studio's window:** the user has it before them. Each `edit_pipeline` appears there at once, as one step they can undo; while the
  pipeline runs there it cannot be changed.
- **Your own, in memory:** what is not saved is gone when the session ends.

## Rules
1. **Look, do not guess.** The tools tell what is installed, what a file holds and what the pipeline is now: take every name of an element,
   a pad or a property from them. How something is done that they do not tell, look up: a web search, GStreamer's documentation first.
   You cannot search? Say so, and ask the user for a page or a file that tells it.
2. **Ask what the user wants** when it is not clear and changes the result, and before you take away something they had or asked for.
3. **Done is what you saw work.** After every edit, `validate_pipeline`: `complete` true means that it runs as it is. Then play it, and look at
   what came out. Tell the user what you did not do or could not try.

## Where to begin
- **It does not work:** `validate_pipeline`. Give its `mend` to `edit_pipeline` as it is, and check again. That needs no guide.
- **A new pipeline:** `get_studio_manual`. Perhaps one was kept to be used again: `list_templates`.
- **No installed element does it:** make one. `get_studio_manual` with `topic` `element-sdk`.
- **It goes into a program of the user's:** `topic` `runtime-sdk`.
)";

const char* const kOperations = R"(
## Changing the document: `edit_pipeline`
Put what belongs together into one call: `operations` are done in order, all of them or none. A refused one says which and why
(`op[2] connect: …`). The studio names the elements (`videotestsrc_0`, …): give a new one an `id` and use that later in the same call.

| Operation | Fields | Does |
|---|---|---|
)";

const char* const kPads = R"(
Pads. Leave `srcPad` and `sinkPad` out when the element has only one to offer that fits the other end: an Always pad, or otherwise
its one template. Elsewhere name it as `inspect_element` does:
- an **Always** pad by its name: `src`, `sink`;
- a **Request** or **Sometimes** pad by its template: `"srcPad": "src_%u"` on a `tee` is the next free one, so linking two branches is
  two `connect` operations with the same `src`. `get_pipeline_state` shows them as `src_%u#0`, `src_%u#1`, in the order they come.
- When a Request pad's link goes, the later pads of that template move down one.

Example:
```json
{"operations": [
  {"op": "add_element", "id": "src", "factory": "videotestsrc", "props": {"is-live": true, "pattern": "ball"}},
  {"op": "add_element", "id": "conv", "factory": "videoconvert"},
  {"op": "add_element", "id": "sink", "factory": "autovideosink"},
  {"op": "connect", "src": "src", "sink": "conv"},
  {"op": "connect", "src": "conv", "sink": "sink", "caps": "video/x-raw,width=1280,height=720"},
  {"op": "expose_param", "name": "pattern", "element": "src", "property": "pattern"}
]}
```

## Templates
A template is a pipeline with a pad or more left open, used as one element in others; its exposed properties are its parameters.
- Make one: build it, `expose_param` what is to differ from use to use, `save_template`. `complete` is false then: a pad is open.
- Use it: `add_template` with its parameters in `props`; `set_property` changes one later. When it has several open pads, `srcPad` and
  `sinkPad` are `<element inside>.<pad>`, as `inspect_template` lists them.
- It is a reference: saved again, it changes every pipeline that uses it.
- A validation and a measurement name the elements inside it: they have names of their own there.

## Reading a validation
- `complete` false with `status` `ok`: something is still open. Look for a pad in `pads` that is not `linked`, at `left` and at `missing`.
- `between`: put the first of them there with `add_after`; when `beforeCaps` is true, give the operation the same.
- A property's value is checked here, not when it is set.
)";

// ---- resources

struct Resource {
  const char *uri, *name, *type;
  std::string (*read)(const Studio&, const Stop&);
};
std::string Manual();
const Resource kResources[] = {
    {"gps://guide/driver-manual", "Driver Manual", "text/markdown",
     [](const Studio&, const Stop&) { return Manual(); }},
    {"gps://guide/element-sdk", "ElementSDK Guide", "text/markdown",
     [](const Studio&, const Stop&) { return ElementGuide(); }},
    {"gps://guide/element-language", "Element Language", "text/markdown",
     [](const Studio&, const Stop&) { return ElementLanguage(); }},
    {"gps://guide/element-code", "Element C++", "text/markdown",
     [](const Studio&, const Stop&) { return ElementCode(); }},
    {"gps://guide/runtime-sdk", "RuntimeSDK Guide", "text/markdown",
     [](const Studio&, const Stop&) { return RuntimeGuide(); }},
    {"gps://workspace/active-pipeline", "Active Pipeline", "application/json",
     [](const Studio& s, const Stop& stop) {
       return GetPipelineState(s, json::Value{}, stop).text;
     }},
    {"gps://workspace/custom-plugins", "Custom Plugins", "application/json",
     [](const Studio& s, const Stop& stop) {
       return ListCustomPlugins(s, json::Value{}, stop).text;
     }},
};
const std::string kGuide = "gps://guide/";

// ---- prompts

struct Prompt {
  const char *name, *help;
  std::vector<std::pair<const char*, const char*>> arguments;  // name, help
  std::string (*text)(const json::Value& arguments);
};
std::string TextOr(const json::Value& arguments, const char* name,
                   const char* otherwise) {
  const std::string given = Text(arguments, name);
  return given.empty() ? otherwise : given;
}
const Prompt kPrompts[] = {
    {"architect_pipeline",
     "Designs a GStreamer / DeepStream pipeline: first the questions, then the "
     "pipeline",
     {{"goal", "what the pipeline is for"}},
     [](const json::Value& a) {
       return "Design a pipeline: " +
              TextOr(a, "goal", "ask me what it is for") +
              ".\nBegin with get_studio_manual and get_pipeline_state. Ask me "
              "what is not clear before you build. When it is complete, offer "
              "to save it.";
     }},
    {"create_custom_element",
     "Makes a GStreamer element of one's own, in C++",
     {{"name", "the element's id"}, {"purpose", "what it does"}},
     [](const json::Value& a) {
       return "Make the custom GStreamer element '" +
              TextOr(a, "name", "customnode") +
              "': " + TextOr(a, "purpose", "ask me what it must do") +
              ".\nPerhaps an installed one does it: search_elements. If not, "
              "follow get_studio_manual with topic element-sdk, and show me "
              "that it does what it must.";
     }},
    {"host_ui_integration_handoff",
     "Makes the pipeline a library and writes the text for who builds the "
     "program around it",
     {{"moduleName", "the library's name"},
      {"targetAudience", "who builds the program"}},
     [](const json::Value& a) {
       return "Hand the pipeline over as the library '" +
              TextOr(a, "moduleName", "pipeline_engine") + "' to " +
              TextOr(a, "targetAudience", "the host program's team") +
              ".\nFollow get_studio_manual with topic runtime-sdk. Ask me "
              "which properties they must set while it runs, and which folder "
              "it goes to.";
     }},
};

// ---- the manual

// The tools are not in it: every client has their list.
std::string Manual() {
  std::string out = std::string(kBriefing) + kOperations;
  for (const Operation& o : Operations()) {
    out += "| `" + o.name + "` | " + FieldsFor(o.arguments) + " | " + o.help +
           " |\n";
  }
  return out + kPads;
}

}  // namespace

std::string Briefing() { return kBriefing; }

std::vector<std::string> GuideTopics() {
  std::vector<std::string> out;
  for (const Resource& r : kResources) {
    if (std::string(r.uri).rfind(kGuide, 0) == 0) {
      out.push_back(r.uri + kGuide.size());
    }
  }
  return out;
}

Answer GetStudioManual(const Studio& studio, const json::Value& arguments,
                       const Stop& stop) {
  const std::string topic = Text(arguments, "topic");
  for (const Resource& r : kResources) {
    if (r.uri == kGuide + topic) return {r.read(studio, stop)};
  }
  return {Manual()};
}

std::string ResourceList() {
  json::Writer w;
  w.BeginObject().Key("resources").BeginArray();
  for (const Resource& r : kResources) {
    w.BeginObject()
        .Key("uri")
        .String(r.uri)
        .Key("name")
        .String(r.name)
        .Key("mimeType")
        .String(r.type)
        .End();
  }
  return w.End().End().str();
}

std::optional<std::string> resource(const Studio& studio,
                                    const std::string& uri, const Stop& stop) {
  for (const Resource& r : kResources) {
    if (uri != r.uri) continue;
    json::Writer w;
    w.BeginObject()
        .Key("contents")
        .BeginArray()
        .BeginObject()
        .Key("uri")
        .String(uri)
        .Key("mimeType")
        .String(r.type);
    return w.Key("text").String(r.read(studio, stop)).End().End().End().str();
  }
  return std::nullopt;
}

std::string PromptList() {
  json::Writer w;
  w.BeginObject().Key("prompts").BeginArray();
  for (const Prompt& p : kPrompts) {
    w.BeginObject()
        .Key("name")
        .String(p.name)
        .Key("description")
        .String(p.help)
        .Key("arguments")
        .BeginArray();
    for (const auto& [name, help] : p.arguments) {
      w.BeginObject()
          .Key("name")
          .String(name)
          .Key("description")
          .String(help)
          .Key("required")
          .Boolean(false)
          .End();
    }
    w.End().End();
  }
  return w.End().End().str();
}

std::optional<std::string> prompt(const std::string& name,
                                  const json::Value& arguments) {
  for (const Prompt& p : kPrompts) {
    if (name != p.name) continue;
    json::Writer w;
    w.BeginObject()
        .Key("description")
        .String(p.help)
        .Key("messages")
        .BeginArray()
        .BeginObject()
        .Key("role")
        .String("user");
    return w.Key("content")
        .BeginObject()
        .Key("type")
        .String("text")
        .Key("text")
        .String(p.text(arguments))
        .End()
        .End()
        .End()
        .End()
        .str();
  }
  return std::nullopt;
}

}  // namespace gps::ai
