---
name: runtime-so-handoff
description: Exports a checked GstPipeStudio pipeline as a shared library that a C or C++ program loads and controls, and writes the instructions for whoever builds that program. Use when a pipeline goes into an application, or another team builds the window around it.
---

# Hand a pipeline to another program

1. `edit_pipeline` with `expose_param` for every property the program must change while it runs. A pad left open on purpose becomes a port: the program pushes
   frames into an open input and gets those of an open output.
2. `validate_pipeline`: `status` is `ok`.
3. `export_pipeline_so` with `moduleName` (small letters, digits, `_`) and `outputDir` (a full path). The folder holds the library, its headers, an example program and
   `INTEGRATION.md`. The machine it runs on needs GStreamer, not GstPipeStudio.
4. `generate_host_integration_prompt` gives the text for the people, or the AI, that build the program around it. Show it to the user.

GstPipeStudio makes the streaming part, not the application's own windows. When the user wants those, this library and that text are what their builder needs.
