// manual.cpp – the manual, the resources and the prompts. See table.h.
#include "ai/tools/table.h"

namespace gps::ai {
namespace {

// The part a client gets at the start of every session.
const char* const kBriefing = R"(# GstPipeStudio — Driver Manual for AI Agents

GstPipeStudio designs, validates and observes real-time GStreamer / NVIDIA DeepStream pipelines. You drive it through
the tools below.

## 1. Which document you work on
- This session has one document, in memory; it starts empty. `open_pipeline` reads a `.conf` file into it,
  `save_pipeline` writes it to one. Nothing is saved on its own: **what is not saved is gone when the session ends.**
- A saved `.conf` is run with `gps-run <file>`.
- Every request and answer is written to the audit log (`mcp_audit.jsonl`). Nothing you do is silent.

## 2. Rules
1. **Look before you name.** Never guess a factory, pad or property name. Find factories with `search_elements`, read
   their pads and properties with `inspect_element`, what is in a media file with `inspect_media`, and the document with `get_pipeline_state`.
2. **Ask before you build** when it matters: media type, resolution and frame rate, CPU or NVIDIA (`memory:NVMM`), the
   network transport, and which values must be changeable at run time.
3. **One change, one batch.** Put every change of one step into a single `edit_pipeline` call: it is done whole or not
   at all.
4. **Always validate.** After every `edit_pipeline`, call `validate_pipeline`. Report success only when its `status` is
   `ok` and `complete` is true. Of a file it writes: when `probe_pipeline_metrics` ended with `eos` and `inspect_media` found
   in it what was asked for.
5. **Stay in scope.** GstPipeStudio builds streaming pipelines. It does not build end-user applications or train models.

## 3. The loop
Inspect (`get_pipeline_state`, `inspect_media`, `search_elements`, `inspect_element`) → plan → mutate (`edit_pipeline`) →
validate (`validate_pipeline`) → observe (`probe_pipeline_metrics`, `inspect_media`) → save (`save_pipeline`). Repeat mutate and
validate until validation is clean.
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

### Reading a validation
- `complete` true: the pipeline runs as it is. `status` `ok` with `complete` false: something is still open. Look for a pad in `pads` that is
  not `linked`, at `left` (elements no source leads to) and at `missing` (pads that never came).
- `pads` tells of a link that works only its src pad and the `caps` that flowed, and everything of a pad that is open.
- A caps mismatch shows as a pad whose `caps` is outside its `allowed`: put `videoconvert`, `audioconvert`, `audioresample` or
  `nvvideoconvert` (between `video/x-raw` and `video/x-raw(memory:NVMM)`) between, or set the link's caps.
- `refused` links are those GStreamer would not make; `diagnostics` are its own messages, errors with `isError` true.
- A property's value is not checked when it is set: a wrong one shows here.
- Give each branch behind a `tee` a `queue`.
- `compositor` keeps a picture's shape and shows a checkerboard where none is: set its `background` to `black`.
- DeepStream: give `nvstreammux` a `batched-push-timeout` (40000), or it waits for ever for a source that ended; a `queue` on each side of
  `nvinfer`. Keep `memory:NVMM` from `nvstreammux` (set `batch-size`, `width`, `height`) through `nvinfer` to `nvdsosd`.

## 5. Resources and prompts
)";

std::string manual() {
    std::string out = kBriefing;
    out += "\n## 4. Tools\n\n| Tool | Arguments | Does |\n|---|---|---|\n";
    for (const Tool& t : tools()) out += "| `" + t.name + "` | " + fieldsFor(t.arguments) + " | " + t.help + " |\n";
    out += kOperations;
    for (const Operation& o : operations()) out += "| `" + o.name + "` | " + fieldsFor(o.arguments) + " | " + o.help + " |\n";
    out += kPads;
    return out + "Resources: `gps://guide/driver-manual` (this text), `gps://workspace/active-pipeline`.\nPrompt: `architect_pipeline` (`goal`).\n";
}

// ---- resources

struct Resource {
    const char *uri, *name, *type;
    Run* read;
};
const Resource kResources[] = {
    {"gps://guide/driver-manual", "Driver Manual", "text/markdown", getStudioManual},
    {"gps://workspace/active-pipeline", "Active Pipeline", "application/json", getPipelineState},
};

// ---- prompts

const char* const kArchitect = "architect_pipeline";
const char* const kArchitectHelp = "Designs a GStreamer / DeepStream pipeline: first the questions, then the pipeline";

}  // namespace

std::string briefing() {
    return std::string(kBriefing) + "\nThe rest of this manual, with every tool, every operation and how pads are named: call `get_studio_manual` before "
                                    "your first `edit_pipeline`.\n";
}

Answer getStudioManual(const Studio&, const json::Value&, const Stop&) { return {manual()}; }

std::string resourceList() {
    json::Writer w;
    w.beginObject().key("resources").beginArray();
    for (const Resource& r : kResources) w.beginObject().key("uri").string(r.uri).key("name").string(r.name).key("mimeType").string(r.type).end();
    return w.end().end().str();
}

std::optional<std::string> resource(const Studio& studio, const std::string& uri, const Stop& stop) {
    for (const Resource& r : kResources) {
        if (uri != r.uri) continue;
        json::Writer w;
        w.beginObject().key("contents").beginArray().beginObject().key("uri").string(uri).key("mimeType").string(r.type);
        return w.key("text").string(r.read(studio, {}, stop).text).end().end().end().str();
    }
    return std::nullopt;
}

std::string promptList() {
    json::Writer w;
    w.beginObject().key("prompts").beginArray().beginObject().key("name").string(kArchitect).key("description").string(kArchitectHelp);
    w.key("arguments").beginArray().beginObject().key("name").string("goal").key("description").string("what the pipeline is for");
    return w.key("required").boolean(false).end().end().end().end().end().str();
}

std::optional<std::string> prompt(const std::string& name, const json::Value& arguments) {
    if (name != kArchitect) return std::nullopt;
    const std::string goal = text(arguments, "goal");
    const std::string text = "Follow Clarify -> Plan -> Mutate -> Validate:\n1. Goal: " + (goal.empty() ? "Design a real-time streaming pipeline" : goal) +
                             "\n2. Call get_pipeline_state, then search_elements and inspect_element to see which elements this machine has.\n"
                             "3. Ask about what is not clear: the media format, hardware acceleration, the network.\n"
                             "4. Build it with edit_pipeline, then call validate_pipeline and probe_pipeline_metrics.\n"
                             "5. When it is complete, offer to save it with save_pipeline.";
    json::Writer w;
    w.beginObject().key("description").string(kArchitectHelp).key("messages").beginArray().beginObject().key("role").string("user");
    return w.key("content").beginObject().key("type").string("text").key("text").string(text).end().end().end().end().str();
}

}  // namespace gps::ai
