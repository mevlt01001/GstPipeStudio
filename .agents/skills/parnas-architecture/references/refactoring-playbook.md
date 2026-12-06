# Parnas Refactoring Playbook

Use this checklist to detect and fix unnecessary, broken, or hard-to-understand code without breaking behavior.

## 1. Detection Signals

- **Unnecessary (Speculative / Dead):**
  - Virtual interface with 0 callers (`git grep`) or 1 implementation and 0 test doubles.
  - 1-to-1 forwarding adapters (`IPluginRegistry`, `ITemplateCatalog` wrapping `FactoryCatalog`).
  - Unused CMake `DEPS`, unused `#include` headers (especially `<gst/gst.h>` or `<Qt...>`), unused local variables.
- **Broken / LSP & Encapsulation Violations:**
  - `QEXPECT_FAIL` or `XFAIL` in `ctest -L contract`.
  - Virtual methods returning `nullptr` / `false` / `GST_FLOW_OK` silently when unsupported (use ISP split or explicit error code like `GST_FLOW_NOT_SUPPORTED`).
  - `const` query methods mutating `mutable` members (`ProjectSection::location`).
  - Hidden reverse linker dependencies (`Q_INIT_RESOURCE` called outside the resource-owning module).
- **Hard to Understand (Bloated / Leaky / Scattered):**
  - Classes `> 400` lines or `> 30` methods (`Controller`, `MainWindow`, `Graph`).
  - `switch`/`if` chains on the same `kind` enum across multiple files (`ExplorerEntry::Kind`, `McpClient`).
  - One secret split across two modules (`.conf` writer in `pipeline/graph`, reader in `pipeline/conf`).
  - Law of Demeter chains reaching through internal getters (`doc->scene()`, `doc->flows()`).

## 2. Safe Refactoring Sequence

1. **Verify contract coverage:** Run `ctest -L contract` before editing. Add a characterization test if a single-implementation face lacks one.
2. **Fix defects & leaks first:** Clear `QEXPECT_FAIL`s, resource-order bugs, and header leaks before moving files.
3. **Split wide interfaces via Strangler Fig:**
   - Create new narrow modules (`<= 8` pure virtuals).
   - Implement new faces alongside the old one.
   - Migrate callers one group per commit.
   - Delete the obsolete wide interface only after `git grep` shows zero callers.
4. **Split bloated modules & move misplaced folders:**
   - Keep pure `git mv` in its own commit (never mix with logic edits).
   - Update `docs/architecture/components.md` from `python3 scripts/component_tree.py`.
5. **Verify subset & full suite:**
   - Check `python3 scripts/check_agents_governance.py && python3 scripts/check_architecture.py`.
   - Confirm Qt-free engine subset (`-DGPS_DIRS="pipeline;gstreamer"`) and full `-j4` `ctest` pass.
