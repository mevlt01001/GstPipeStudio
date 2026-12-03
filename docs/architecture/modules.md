# Modular Structure (Parnas' Two Structures)

Sources: Parnas (1972) *On the Criteria To Be Used in Decomposing Systems into Modules*; Parnas (1979) *Designing
Software for Ease of Extension and Contraction*; Parnas, Clements, Weiss (1985) *The Modular Structure of Complex Systems*.

## The eight rules

1. **Module = folder + target + one job.** Every node of the tree is a module: one folder, one CMake target, and one
   job stated in one sentence on its header's first line (`// name.h – <job>.`). A job sentence that needs "and" is two
   modules.
2. **Module structure ("what is part of what") is a tree.** Folders follow this tree only. A module's folder is chosen
   by what it belongs to, never by who uses it.
3. **Uses structure ("who needs whom") is an acyclic DAG, not a tree.** One module may have several users (for example,
   `ElementView` is used by the canvas and the document; `Graph` by dozens). The uses graph has no cycles; a module only
   uses modules below it (`level 0` = uses nothing; a module's `level = 1 + max(level of each module it uses)`); it never
   uses a module above it or any of its own folder ancestors. The uses structure is declared in CMake (`DEPS`), checked
   by `scripts/check_architecture.py`, and drawn with `scripts/check_architecture.py --levels`, not by folders.
4. **No "private part" special case.** A module used by one module today may gain more users later; the build allows it
   (`PARTS` are linked publicly so a second user can also link them without restructuring).
5. **Owner wiring and OOP at three places.** Siblings that must cooperate at runtime are wired by their owner (interface,
   callback, or signal). OOP rules apply at three places:
   - *Between modules:* ADP (no cycles), SDP (depend in the direction of stability), CCP (what changes together lives
     together).
   - *At a module's face:* information hiding, DIP, ISP, and LSP for polymorphic types.
   - *Inside a module:* SRP, encapsulation, and Law of Demeter.
6. **Types.** A polymorphic type (a base with variants) is its own types module; variants derive from it in their own
   modules. A non-polymorphic type lives in the module it is part of.
7. **Qt dependency rule.** Modules used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`,
   `gps-monitor`, `gps-import`, and the `gstgpsconf` GStreamer plugin) never link or include Qt. Today these are
   `pipeline/` and `gstreamer/`, plus standalone `sdk/`.
8. **Stateless shared modules.** Shared modules keep no application state (settings, user folders, environment
   variables); the process owner reads them and passes them down.

`scripts/check_architecture.py` checks these rules. Remaining legacy violations are listed in
`scripts/architecture_violations.txt`; that list only shrinks.

## The root and its gates

The repository root (`PipelineStudioGUI`) owns the top-level modules and its **gates** — one entry source per program:

| Gate | Program | Uses |
|---|---|---|
| `main.cpp`, `gstpipestudio.cpp` | `gstpipestudio` (desktop window) | `gui/`, `studio/`, `vocabulary/`, `pipeline/` |
| `gps-inspect`, `gps-update`, `gps-run`, `gps-import`, `gps-monitor` | Qt-free engine programs | `gstreamer/`, `pipeline/` |
| `gstgpsconf.cpp` | `gstgpsconf` GStreamer plugin | `gstreamer/`, `pipeline/` |
| `gps-mcp.cpp` | `gps-mcp` MCP server | `studio/`, `vocabulary/`, `pipeline/` |

## Top-level folders

| Folder | Role |
|---|---|
| `pipeline/` | Pure C++17 authored pipeline model, `.conf` codec, templates, runtime diagnostics, wire JSON (Qt-free, GStreamer-free). |
| `vocabulary/` | Shared Qt Core/Gui types and helpers (`notice`, `buildinfo`, `contract`, `supportreport`, `apppaths`, `settings`, `canvas/`, `files/`, `components/`). |
| `gstreamer/` | Qt-free GStreamer inspection, launch import, bin builder, live telemetry, and execution session. |
| `studio/` | Headless application logic: documents, catalog, templates, plugins, export compiler, MCP server/tools, backups, environment. |
| `gui/` | Qt6 Widgets presentation: main window, document tabs, canvas, drawer, panes, Explorer, dialogs, chrome, theme. |
| `sdk/` | Standalone `sdk/element` and `sdk/runtime` (zero Qt, zero headers from product modules). |

## CMake representation

- `gps_component(<target> [QT] DEPS <target>... [PARTS <folder>...])` — builds a module in its folder. `DEPS` and `PARTS`
  are linked publicly (`PUBLIC` / `INTERFACE`) so any module can link a lower-level module.
- `gps_family(<target> [QT] DEPS <target>... MEMBERS <folder>...)` — builds a polymorphic base (`<target>_base`) and its
  variant member modules (`<target>_<member>`).
- `gps_node(<target> <child>...)` — groups child targets into an umbrella `INTERFACE` target.
