# `app` — Application Use Cases & MCP

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 (component-tree skill).
- **Lakos Levels 4–5:** Qt6 Core/Gui/Network + `pipeline` + `core`. Zero `QtWidgets`, zero `<gst/...>`.
- **Contracts (`contracts/`):** `gps_app_contracts` `INTERFACE` target (`IMcpTool`, `IPipelineExporter`).
- **Layout:** one folder per component under its node (`model`, `paths`, `layout`, `settings`, `helpers`, `files`, `components`, `process`, `document`, `compiler`, `mcp`, `sessions`); dependencies only go down (root `AGENTS.md` section 0).
- **Extension rule:** Add new MCP tools as `IMcpTool` components under `app/mcp/tools/<tool>/` and register them via `ExtensionRegistry<IMcpTool>` — never bloat `McpServerCore` with `if/else` dispatch.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L application --output-on-failure'
  ```
