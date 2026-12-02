# `src/app` — Application Use Cases & MCP

- **Lakos Levels 4–5:** Qt6 Core/Gui/Network + `src/pipeline` + `src/core`. Zero `QtWidgets`, zero `<gst/...>`.
- **Contracts (`contracts/`):** `gps_app_contracts` `INTERFACE` target (`IMcpTool`, `IPipelineExporter`).
- **Layout:** one folder per component under its node (`model`, `paths`, `layout`, `settings`, `helpers`, `files`, `components`, `process`, `document`, `compiler`, `mcp`, `sessions`); a node uses only the nodes before it.
- **Extension rule:** Add new MCP tools as `IMcpTool` components under `src/app/mcp/tools/<tool>/` and register them via `ExtensionRegistry<IMcpTool>` — never bloat `McpServerCore` with `if/else` dispatch.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L application --output-on-failure'
  ```
