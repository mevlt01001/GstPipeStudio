---
name: pipeline-architect
description: Design, modify, validate, and performance-debug GStreamer and NVIDIA DeepStream pipelines in GstPipeStudio via gps-mcp tools. Use when building a pipeline, importing gst-launch, fixing caps negotiation errors, or profiling latency and drops.
---

# Pipeline Architect (GstPipeStudio)

Follow the **Clarify -> Inspect -> Plan -> Atomic Mutate -> Validate & Probe** loop whenever designing or modifying a pipeline.

## 1. Clarify & Inspect First
1. Call `get_pipeline_state` to see the current graph, exposed parameters, and last validation diagnostics.
2. Call `search_elements` (`query`, `role`: `source|filter|sink`, `caps`, `limit`) to find real factories available on the user's machine.
3. Call `inspect_element` (`factory`) to verify exact pad names (`src`, `sink`, `sink_%u`), presence (`Always`, `Request`, `Sometimes`), caps, and writable property names/enums.

## 2. Atomic Batch Mutation (`edit_pipeline`)
Send all graph changes of one step in a single `edit_pipeline` call (`operations` array): the user gets **one clean Undo
step**, and nothing changes if one operation fails. Give `add_element` an `id` to refer to it later in the same call.
The operations (`clear`, `add_element`, `remove_element`, `set_property`, `connect`, `disconnect`, `set_link_caps`,
`expose_param`, `add_gst_launch`, `auto_align`) and their fields are listed in the driver manual: call
`get_studio_manual` once per session.

## 3. DeepStream & Remote GPU Offload Rules
- **NVIDIA DeepStream:** Match `memory:NVMM` caps across `nvvideoconvert`, `nvstreammux` (`batch-size`, `width`, `height`), `nvinfer`, and `nvdsosd`. Insert `nvvideoconvert` when crossing between CPU (`video/x-raw`) and GPU (`video/x-raw(memory:NVMM)`).
- **Remote GPU / Server Offload:** Model explicitly with streaming elements (`udpsink`, `rtph264pay`, `rtspsink`, `srtserversink`, `tcpclientsink`) rather than assuming hidden RPC.

## 4. Validate & Probe (`validate_pipeline`, `probe_pipeline_metrics`)
1. Always call `validate_pipeline` after `edit_pipeline`. Inspect `status`, `errorElement`, `diagnostics`, `missing` (dynamic pads that did not appear), and `refused` links.
2. If caps mismatch occurs, check `pads[].caps` vs `pads[].allowed` and insert `videoconvert`, `audioconvert`, `audioresample`, `nvvideoconvert`, or explicit link caps.
3. For live performance checks, call `probe_pipeline_metrics` (`durationMs`: 1000–3000) and inspect per-element `processingMs`, `queueMs`, `dropRatePercent`, and `ageMs` to locate bottlenecks or dropped buffers.
