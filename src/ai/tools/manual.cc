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

// The part a client gets at the start of every session.
const char* const kBriefing = R"(# GstPipeStudio — Driver Manual for AI Agents

GstPipeStudio designs, validates and observes real-time GStreamer / NVIDIA DeepStream pipelines. You drive it through
the tools below.

## 1. Which document you work on
- **The studio's window is open:** you work on the document in front of the user, together with them. Each
  `edit_pipeline` appears there at once and is one step the user can undo. When the user goes to another tab, your next call
  says so: look again with `get_pipeline_state`. While the pipeline runs there, it cannot be changed: ask the user to stop it.
- **It is not:** this session has one document of its own, in memory; it starts empty, and **what is not saved is gone when
  the session ends.**
- `open_pipeline` opens a `.conf` file, `save_pipeline` writes one, when the user asked for it. Nothing is saved on its own. `get_pipeline_state` tells
  `where` the document is.
- A saved `.conf` is run with `gps-run <file>`.
- Every request and answer is written to the audit log (`mcp_audit.jsonl`). Nothing you do is silent.

## 2. Rules
1. **Look before you name.** Never guess a factory, pad or property name. Find factories with `search_elements`, read
   their pads and properties with `inspect_element`, what is in a media file with `inspect_media`, and the document with `get_pipeline_state`.
2. **Do not guess what you do not know.**
   - *How* something is done is yours to find out: first among what is installed (rule 1), then in GStreamer's documentation, with a web
     search. You cannot search the web? Say so, and ask the user for a page or a file that tells it.
   - *What* they want is theirs to say. Ask when it matters and is not clear: media type, resolution and frame rate, CPU or NVIDIA
     (`memory:NVMM`), the network transport, which values must be changeable at run time; and before you take away something they had.
3. **One change, one batch.** Put every change of one step into a single `edit_pipeline` call: it is done whole or not
   at all.
4. **Always validate.** After every `edit_pipeline`, call `validate_pipeline`. Report success only when its `status` is
   `ok` and `complete` is true. Of a file it writes: when `probe_pipeline_metrics` ended with `eos` and `inspect_media` found
   in it what was asked for. Before you say that something works, play it; then say too what of the request is not done.
5. **Stay in scope.** GstPipeStudio builds streaming pipelines. It does not build end-user applications or train models.

## 3. The loop
**A pipeline that does not work:** call `validate_pipeline` first. When its `mend` is not null, those are the operations for `edit_pipeline` that
should cure it: do them, validate again. You need no manual and no inspection for that.

**A new one:** Inspect (`get_pipeline_state`, `inspect_media`, `search_elements`, `inspect_element`) → plan → mutate (`edit_pipeline`) →
validate (`validate_pipeline`) → observe (`probe_pipeline_metrics`, `inspect_media`) → save (`save_pipeline`). Repeat mutate and
validate until validation is clean.

More than pipelines:
- **Was it built before?** `list_templates` lists the pipelines that were saved to be used in others; `add_template` puts one in as if it were
  one element. What the user will want again, keep with `save_template`.
- **No installed element does it?** Make one: `get_studio_manual` with `topic` `element-sdk`, then `scaffold_custom_plugin`. Search first.
- **For a program of the user's?** Make it a library: `topic` `runtime-sdk`, then `export_pipeline_so`.
)";

const char* const kOperations = R"(
### Changing the document: `edit_pipeline`
`operations` is a list, done in order: all of them or none. A refused one says which and why (`op[2] connect: …`). The
studio names the elements (`videotestsrc_0`, …): give a new one an `id` and use that in later operations of the same call.

| Operation | Fields | Does |
|---|---|---|
)";

const char* const kPads = R"(
Pads. Leave `srcPad` and `sinkPad` out when the element has only one to offer that fits the other end: an Always pad, or otherwise
its one template. Elsewhere name it as `inspect_element` does:
- an **Always** pad by its name: `src`, `sink`;
- a **Request** or **Sometimes** pad by its template: `"srcPad": "src_%u"` on a `tee` is the next free one, so linking two branches is
  two `connect` operations with the same `src`. `get_pipeline_state` shows them as `src_%u#0`, `src_%u#1`, in the order they come.
- When a Request pad's link goes, the later pads of that template move down one. On an `nvstreamdemux` a pad's number is
  the stream it carries, so there the later branches then carry another stream.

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

### Templates
A template is a pipeline with a pad or more left open, used as one element in others; its exposed properties are its parameters.
- Make one: build it, `expose_param` (`remove_param` takes it back) what is to differ from use to use, `validate_pipeline` (`complete` is false: a pad is open), `save_template`.
- Use it: `add_template` with its parameters in `props`; `set_property` changes one later. Leave `srcPad` and `sinkPad` out when it has one open pad that
  fits; otherwise they are `<element inside>.<pad>`, as `inspect_template` lists them.
- Two of them are two references: when the template is saved again, every pipeline that uses it changes with it.
- A validation and a measurement name the elements inside it, not the template: they have names of their own there.

### Reading a validation
- `mend` is not null: the studio knows the cure. Give those operations to `edit_pipeline` as they are, and validate again.
- `complete` true: the pipeline runs as it is. `status` `ok` with `complete` false: something is still open. Look for a pad in `pads` that is
  not `linked`, at `left` (elements no source leads to) and at `missing` (pads that never came).
- `pads` tells of a link that works only its src pad and the `caps` that flowed, and everything of a pad that is open.
- Where two formats do not meet, a diagnostic says it in words, with the `element` and `pad` whose link it is, and `between`: the installed
  factories that make the one into the other. Put the first there with `add_after`, and validate again; `beforeCaps` true: give the operation the same.
- `refused` links are those GStreamer would not make; other `diagnostics` are its own messages, errors with `isError` true.
- A property's value is not checked when it is set: a wrong one shows here.
- Give each branch behind a `tee` a `queue`.
- `compositor`: where a picture goes is a property of its pad. Give it to the `connect` into it, `"sinkPadProps": {"xpos": 640, "ypos": 0}`.
- `compositor` keeps a picture's shape and shows a checkerboard where none is: set its `background` to `black`.
- DeepStream: give `nvstreammux` a `batched-push-timeout` (40000), or it waits for ever for a source that ended; a `queue` on each side of
  `nvinfer`. Keep `memory:NVMM` from `nvstreammux` (set `batch-size`, `width`, `height`) through `nvinfer` to `nvdsosd`.

## 5. Resources and prompts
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
       return "Follow Clarify -> Plan -> Mutate -> Validate:\n1. Goal: " +
              TextOr(a, "goal", "Design a real-time streaming pipeline") +
              "\n2. Call get_pipeline_state, then search_elements and "
              "inspect_element to see which elements this machine has.\n"
              "3. Ask about what is not clear: the media format, hardware "
              "acceleration, the network.\n"
              "4. Build it with edit_pipeline, then call validate_pipeline and "
              "probe_pipeline_metrics.\n"
              "5. When it is complete, offer to save it with save_pipeline.";
     }},
    {"create_custom_element",
     "Makes a GStreamer element of one's own, in C++",
     {{"name", "the element's id"}, {"purpose", "what it does"}},
     [](const json::Value& a) {
       return "Make the custom GStreamer element '" +
              TextOr(a, "name", "customnode") +
              "': " + TextOr(a, "purpose", "ask what it must do") +
              ".\n1. Call search_elements: perhaps an installed element does "
              "it.\n2. Call get_studio_manual with topic element-sdk.\n"
              "3. Call scaffold_custom_plugin, then write its work: "
              "set_custom_plugin_script with a script in the element "
              "language, or set_custom_plugin_hole with C++.\n"
              "4. Call analyze_custom_plugin, then build_custom_plugin until "
              "its status is ok, and try_custom_plugin: is that what it must "
              "do?\n5. Use it in a small pipeline and call validate_pipeline.";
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
              ".\n1. Expose every property they must set while it runs: "
              "edit_pipeline, expose_param.\n2. Call validate_pipeline.\n"
              "3. Ask which folder it goes to, then call "
              "export_pipeline_so.\n4. Call generate_host_integration_prompt "
              "and give them its text.";
     }},
};

// ---- the manual

std::string Manual() {
  std::string out = kBriefing;
  out += "\n## 4. Tools\n\n| Tool | Arguments | Does |\n|---|---|---|\n";
  for (const Tool& t : Tools()) {
    out += "| `" + t.name + "` | " + FieldsFor(t.arguments) + " | " + t.help +
           " |\n";
  }
  out += kOperations;
  for (const Operation& o : Operations()) {
    out += "| `" + o.name + "` | " + FieldsFor(o.arguments) + " | " + o.help +
           " |\n";
  }
  out += kPads;
  out += "Resources: ";
  for (const Resource& r : kResources) {
    out += std::string(&r == kResources ? "`" : ", `") + r.uri + "`";
  }
  out += ".\nPrompts: ";
  for (const Prompt& p : kPrompts) {
    out += std::string(&p == kPrompts ? "`" : ", `") + p.name + "` (";
    for (const auto& [name, help] : p.arguments) {
      out += (name == p.arguments[0].first ? "`" : ", `") + std::string(name) +
             "`";
    }
    out += ")";
  }
  return out + ".\n";
}

}  // namespace

std::string Briefing() {
  return std::string(kBriefing) +
         "\nThe rest of this manual, with every tool, every operation and how "
         "pads are named: call `get_studio_manual` before you build something "
         "new. To mend what does not work, do not: `validate_pipeline` gives "
         "the operations for `edit_pipeline` in its `mend`.\n";
}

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
