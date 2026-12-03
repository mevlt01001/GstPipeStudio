# `export` — a pipeline compiled into a module

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow the module rule
  (`docs/architecture/modules.md`): a module uses its own code, its direct children's faces and libraries.
- **No widgets, no GStreamer.** The module is built by cmake from generated sources, outside this process.
- **Face:** `pipelinecompiler.h` (compile, compileAsync, the shared-library exporter) and `ipipelineexporter.h` (the
  options, the result, the exporter Protocol Class). The caller says where a custom element's `.so` is
  (`pluginModule`); export knows nothing of the plugins.
- **Own code:** `pipelinecompiler` checks the name, flattens the graph, finds its boundary ports, copies what the
  module needs and runs the build.
- **Children:** `modulename/` (the name rules), `source/` (the generated C++; its parts `tables/`, `bin/`, `abi/`,
  `plugin/`), `docs/` (the example host and the integration guide), `build/` (the build tree and running cmake). They
  take plain values (the flattened graph, the ports, the name, version and description), never export's options.
- **Libraries it uses:** the product's language, `lib/boundaryports` and `lib/cescape`.
