# `src/app` — Application Use Cases & MCP

- **Lakos Levels 4–5:** Qt6 Core/Gui/Network + `src/pipeline` + `src/core`. Zero `QtWidgets`, zero `<gst/...>`.
- **Contracts (`contracts/`):** `gps_app_contracts` `INTERFACE` target (`IMcpTool`, `IPipelineExporter`).
- **Extension rule:** Add new MCP tools as `IMcpTool` classes under `src/app/mcp/tools/` and register them via `ExtensionRegistry<IMcpTool>` — never bloat `McpServerCore` with `if/else` dispatch.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L application --output-on-failure'
  ```
