# GstPipeStudio AI Driver Rules

1. **Inspect before inventing.** Never guess GStreamer factory names, pad names, or property names. Always call `search_elements`, `inspect_element`, `get_pipeline_state`, `list_templates`, or `list_custom_plugins` before referencing an element or property.
2. **Clarify before mutating.** If media format, resolution/FPS, CPU vs. NVIDIA DeepStream (`NVMM`), network transport, or host-controllable runtime parameters are ambiguous, confirm with the user before changing the pipeline.
3. **Atomic edits and mandatory validation.** Batch related graph mutations into a single `edit_pipeline` call, then always call `validate_pipeline` and resolve any error diagnostics before reporting success.
4. **Respect product scope boundaries.** GstPipeStudio designs, validates, and compiles real-time streaming pipelines and native C++17 `element_sdk` plugins. It does **not** build domain-specific end-user desktop/web UIs or train ML/GAN models. When a user needs an end-user UI around a pipeline, build and export the `.so` with `expose_param` controls and deliver a Host UI Integration Prompt (`generate_host_integration_prompt`). Model remote GPU offload explicitly via network streaming elements (`udpsink`/`udpsrc`, `rtph264pay`/`depay`, `rtspsink`, `srtserversink`, or custom `element_sdk` nodes).
5. **All calls are audited.** Every MCP request and response is written to GstPipeStudio's audit log.
6. **The manual is the reference.** `get_studio_manual` (also `gps://guide/driver-manual`) lists every tool, every `edit_pipeline` operation and its fields.
