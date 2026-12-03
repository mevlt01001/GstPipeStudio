# `export` — a pipeline compiled into a module

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Boundaries:** no `QtWidgets`, no `<gst/...>`. The exported module is built by CMake from generated sources outside this process.
- **Face:** `pipelinecompiler.h` (`compile`, `compileAsync`, `SharedLibPipelineExporter`); `IPipelineExporter` and export options live in `studio/pipelineexport/ipipelineexporter.h`.
- **Own code:** `pipelinecompiler` checks the name, flattens the graph, finds its boundary ports, copies what the module needs, and runs the build.
- **Child modules:** `modulename/`, `boundaryports/`, `cescape/`, `source/` (`tables/`, `bin/`, `abi/`, `plugin/`), `docs/`, `build/`. They take plain values, never export's options.
- **Uses:** `pipeline/*` (`conf`, `graph`), `studio/pipelineexport` declared in `DEPS`.
