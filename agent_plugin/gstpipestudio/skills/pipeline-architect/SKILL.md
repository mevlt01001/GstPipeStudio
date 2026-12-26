---
name: pipeline-architect
description: Builds, changes, checks and measures GStreamer and NVIDIA DeepStream pipelines with GstPipeStudio's gps-mcp tools. Use when making a pipeline, importing a gst-launch command, reusing a template, mending a caps error, or finding what is slow or drops pictures.
---

# Build, mend and measure a pipeline

- **It does not work:** `validate_pipeline`; give its `mend` to `edit_pipeline` as it is, and check again.
- **It is slow or loses pictures:** `probe_pipeline_metrics` for a few seconds. Its `explanation` says what sets the pace and what would help.
- **A new one, or a `gst-launch` command to take over:** `get_studio_manual` first.
