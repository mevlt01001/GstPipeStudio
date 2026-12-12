---
name: runtime-so-handoff
description: Export a validated GstPipeStudio pipeline as a dual-personality compiled .so shared library (RuntimeSDK C/C++ host module + native GstBin plugin) and generate a Host UI Integration Prompt. Use when embedding a pipeline into a C/C++ application or handing off a streaming backend to a UI team.
---

# Compiled `.so` Export & Host UI Handoff

Use this workflow when the user wants to embed a GstPipeStudio pipeline inside an external C/C++ application or build an end-user UI (e.g., live-streamer face-swap/GAN controller, industrial monitor, or custom operator console) around the pipeline.

## 1. Export & Handoff Steps
1. **Expose runtime controls:** In `edit_pipeline`, add `expose_param` operations for every property the host app or UI needs to adjust at runtime (`{"op": "expose_param", "name": "gain", "element": "myfilter_0", "property": "gain"}`).
2. **Validate first:** Run `validate_pipeline` and confirm `status == "ok"` and `complete == true` (or false only for the pads the host is to push into or read from).
3. **Compile `.so`:** Call `export_pipeline_so` with `moduleName` (lowercase letters, digits, underscores), `outputDir` (a full path), and optional `version` / `description`.
   - Produces `lib<moduleName>.so` (dual-personality: C99 `gps_pipeline_get_module_v1` ABI + native `GstBin` GStreamer plugin), `include/gps_runtime/{abi.h,pipeline.hpp}`, `example_host.cpp`, and `INTEGRATION.md`.
4. **Generate Host UI Team Prompt:** Call `generate_host_integration_prompt` (`moduleName`, `targetAudience`, `extraNotes`) and present the generated integration instructions clearly to the user.

## 2. Host C++ Integration (`runtime_sdk/`)
```cpp
#include "gps_runtime/pipeline.hpp"

std::string err;
auto pipe = gps::runtime::Pipeline::open("./libmy_engine.so", &err);
if (!pipe) { /* handle err */ }
pipe->setParam("gain", "0.75");
pipe->start();
// ... poll pipe->metrics() on a UI timer, pushFrame() / setFrameCallback() for the pads that were left open ...
pipe->stop();
```

## 3. Scope Guidance for End-User UI Requests
- If the user asks for a custom end-user application UI (e.g., "I am a live streamer and want a GUI to switch faces/effects live"), explain clearly that GstPipeStudio builds and compiles the **real-time streaming engine (`.so`)** and exposes runtime controls (`setParam`, UDP/network inputs, pushed and received frames), then deliver the compiled `.so` + `generate_host_integration_prompt` output so their UI team or frontend agent can drive it cleanly.
