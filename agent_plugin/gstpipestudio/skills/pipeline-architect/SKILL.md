---
name: pipeline-architect
description: Builds, changes, checks and measures GStreamer and NVIDIA DeepStream pipelines with GstPipeStudio's gps-mcp tools. Use when making a pipeline, importing a gst-launch command, reusing a template, mending a caps error, or finding what is slow or drops pictures.
---

# Build and mend a pipeline

**To mend one that does not work,** begin with `validate_pipeline`, not with the manual. When its `mend` is not null, give those operations to
`edit_pipeline` as they are, validate again, and you are done.

**To build one,** call `get_studio_manual` once: it lists every tool, every `edit_pipeline` operation and how pads are named.

1. **Look.** `get_pipeline_state` for what is there. `inspect_media` for a file the user names. `list_templates` for what was kept to be used again.
   `search_elements` (`query`, `role`, `caps`), then `inspect_element` for the exact pads, caps and properties.
2. **Change** with one `edit_pipeline`: nothing changes if one operation fails. Give `add_element` and `add_template` an `id`, and use it later in the
   same call.
3. **Check** with `validate_pipeline`. Read `status`, `complete`, `errorElement`, `diagnostics`, `missing` (pads that never came), `refused` (links) and
   `left` (elements no source leads to). Where two formats do not meet, compare a pad's `caps` with its `allowed`, and put `videoconvert`, `audioconvert`,
   `audioresample`, `videoscale` or `nvvideoconvert` between them.
4. **Measure** with `probe_pipeline_metrics` for 1 to 3 seconds. The slow element is the one with the highest processing time; the losses show at the queue or
   the sink that could not keep up.

DeepStream: keep `memory:NVMM` from `nvstreammux` through `nvinfer` to `nvdsosd`, and cross to the CPU with `nvvideoconvert`. Work on another machine is modelled with
elements that stream (`udpsink`, `rtspclientsink`, `srtsink`).
