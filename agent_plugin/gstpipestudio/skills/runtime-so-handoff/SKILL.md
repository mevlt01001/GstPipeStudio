---
name: runtime-so-handoff
description: Exports a checked GstPipeStudio pipeline as a shared library that a C or C++ program loads and controls, and writes the instructions for whoever builds that program. Use when a pipeline goes into an application, or another team builds the window around it.
---

# Hand a pipeline to another program

`get_studio_manual` with `topic` `runtime-sdk` tells the way: what to expose, `export_pipeline_so`, and the text for whoever builds that program
(`generate_host_integration_prompt`). Show that text to the user.
