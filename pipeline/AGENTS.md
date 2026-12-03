# `pipeline` — Pure C++17 Pipeline Domain Model

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Qt-free, GStreamer-free:** pure C++17 only. Used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`, `gps-monitor`, `gps-import`), `gstgpsconf`, `studio/`, and `gui/`. Never include Qt or `<gst/...>`.
- **Modules:** `files/`, `launchtext/`, `runtime/`, `capstext/`, `graph/` (with `pads/`), `names/`, `templates/`, `catalog/`, `pipeline/`, `nodes/`, `conf/`, `wire/` (with `json/`).
- **Owns:** `Graph`, `GraphEditor`, `IAction`, `IExecutionBackend`, `.conf` codec, `TemplateInstance` semantics, and `ElementDiagnostic`.
- **Extension rule:** Add graph operations as `IAction` implementations; never pull Qt or GStreamer headers into this directory.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L unit --output-on-failure'
  ```
