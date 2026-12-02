# `src/pipeline` — Pure C++17 Pipeline Domain Model

- **Lakos Level 1:** Zero Qt, zero GStreamer. Depends only on the C++17 standard library and `src/core`.
- **Layout:** one folder per component under its node (`text`, `runtime`, `capstext`, `graph`, `templates`, `catalog`, `document`, `formats`).
- **Owns:** `Graph`, `GraphEditor`, `IAction`, `IExecutionBackend`, `.conf` codec, `TemplateInstance` semantics, and `ElementDiagnostic`.
- **Extension rule:** Add graph operations as `IAction` implementations; never pull Qt or GStreamer headers into this directory.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L unit --output-on-failure'
  ```
