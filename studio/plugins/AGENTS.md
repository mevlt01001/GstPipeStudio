# `plugins` — custom element plugins

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Boundaries:** no `QtWidgets`, no `<gst/...>`. Plugins are built by CMake and inspected through `gps-inspect` outside this process.
- **Face:** `pluginlibrary.h`: `PluginLibrary` (`ComponentCatalog`, `IComponentLibrary`, `PluginStore`) and `IPluginRegistry` (what it needs of the element catalog). The owner hands in the catalog and connects `ready` to `changed()`.
- **Own code:** `pluginlibrary` creates, edits, builds, imports, exports, and lists plugins and their build state.
- **Child modules:** `scaffold/` (sources generated from a spec), `toolchain/` (building a plugin and inspecting its module).
- **Uses (`DEPS`):** `studio/pluginstore`, `studio/pluginspec`, `studio/componentcatalog`, `studio/componentlibrary`, `studio/helperclient`, `studio/pluginpaths`, `studio/contract`, and the element SDK through generated sources.
