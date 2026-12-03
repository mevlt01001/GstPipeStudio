# `plugins` — custom element plugins

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow the module rule
  (`docs/architecture/modules.md`): a module uses its own code, its direct children's faces and libraries.
- **No widgets, no GStreamer.** Plugins are built by cmake and inspected through gps-inspect, outside this process.
- **Face:** `pluginlibrary.h`: the plugin library, a component provider (`lib/componentprovider`), and
  `IPluginRegistry`, what it needs of the element catalog. The owner hands in the catalog it keeps and connects the
  catalog's `ready` to `changed()`; plugins knows nothing of the catalog module.
- **Own code:** `pluginlibrary` creates, edits, builds, imports, exports and lists the plugins and their build state.
- **Children:** `scaffold/` (the sources made from a spec), `toolchain/` (building a plugin and inspecting its module).
- **Libraries it uses:** `lib/pluginspec` (a plugin's specification), `lib/componentprovider`, `lib/contract`,
  `lib/helperclient`, `lib/pluginpaths`, and the element SDK through the generated sources.
