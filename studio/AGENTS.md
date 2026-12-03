# `studio` — Headless Application Logic & MCP

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Boundaries:** Qt6 Core/Gui/Network + `pipeline/` + `vocabulary/`. Zero `QtWidgets`, zero `<gst/...>`.
- **Modules:** `documents/` (`document/`, `backup/`), `catalog/`, `templates/`, `plugins/`, `export/`, `agents/` (MCP server, bridge, tools, audit, clients, registry), `backups/`, `environment/`, `diagnosticlog/`, `viewpreferences/`, `projecttarget/`, and helpers. Dependencies declared in `DEPS` stay acyclic and never point to a folder ancestor.
- **Extension rule:** Add new MCP tools as `IMcpTool` modules under `studio/agents/tools/<tool>/` and register them via `ExtensionRegistry<IMcpTool>`.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L application --output-on-failure'
  ```
