---
name: pipeline-architect
description: Design, modify, validate, and performance-debug GStreamer and NVIDIA DeepStream pipelines in GstPipeStudio via gps-mcp tools. Use when building a pipeline, importing gst-launch, reusing a saved pipeline as a template, fixing caps negotiation errors, or profiling latency and drops.
---

# Pipeline Architect (GstPipeStudio)

Follow the **Clarify -> Inspect -> Plan -> Atomic Mutate -> Validate & Probe** loop whenever designing or modifying a pipeline. Call
`get_studio_manual` once per session: it lists every tool, every `edit_pipeline` operation and how pads are named.

## 1. Clarify & Inspect First
1. Call `get_pipeline_state` to see the current graph, exposed parameters, and last validation.
2. Call `inspect_media` for a file the user names, and `list_templates` for what was saved to be used again.
3. Call `search_elements` (`query`, `role`: `source|filter|sink`, `caps`, `limit`) to find factories of the user's machine, then
   `inspect_element` (`factory`) for exact pad names (`src`, `sink_%u`), presence, caps, and property names and values.

## 2. Atomic Batch Mutation (`edit_pipeline`)
Send all changes of one step in a single `edit_pipeline` call (`operations`): nothing changes if one of them fails. Give `add_element` and
`add_template` an `id` to refer to it later in the same call.

## 3. DeepStream & Remote GPU Offload Rules
- **NVIDIA DeepStream:** Keep `memory:NVMM` from `nvstreammux` (`batch-size`, `width`, `height`, `batched-push-timeout`) through `nvinfer` to
  `nvdsosd`. Insert `nvvideoconvert` when crossing between CPU (`video/x-raw`) and GPU (`video/x-raw(memory:NVMM)`).
- **Remote GPU / Server Offload:** Model explicitly with streaming elements (`udpsink`, `rtph264pay`, `rtspclientsink`, `srtserversink`,
  `tcpclientsink`) rather than assuming hidden RPC.

## 4. Validate & Probe (`validate_pipeline`, `probe_pipeline_metrics`)
1. Always call `validate_pipeline` after `edit_pipeline`. Look at `status`, `complete`, `errorElement`, `diagnostics`, `missing` (dynamic pads
   that did not appear), `refused` links and `left` (elements no source leads to).
2. On a caps mismatch, compare a pad's `caps` with its `allowed` and insert `videoconvert`, `audioconvert`, `audioresample`,
   `nvvideoconvert`, or explicit link caps.
3. For live performance, call `probe_pipeline_metrics` (`durationMs`: 1000–3000) and compare the elements' `processingMs`, `queueMs`,
   `dropRatePercent`, and `ageMs`. A file it writes is finished only when the answer's `status` is `eos`.
