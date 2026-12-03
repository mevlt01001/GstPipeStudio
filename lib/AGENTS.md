# `pipeline` — Pure C++17 Pipeline Domain Model

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 (component-tree skill).
- **Lakos Level 1:** Zero Qt, zero GStreamer. Depends only on the C++17 standard library and `core`.
- **Layout:** the level's foundation, one folder per component right under `pipeline/` (`graph`, `pads`, `names`, `templates`, `pipeline`, `nodes`, `actions`, `conf`, …); `wire` owns its part `json` ([module guide](../docs/architecture/module-guide.md) section 3).
- **Owns:** `Graph`, `GraphEditor`, `IAction`, `IExecutionBackend`, `.conf` codec, `TemplateInstance` semantics, and `ElementDiagnostic`.
- **Extension rule:** Add graph operations as `IAction` implementations; never pull Qt or GStreamer headers into this directory.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L unit --output-on-failure'
  ```
