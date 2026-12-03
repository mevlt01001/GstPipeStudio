# Module guide: the tree every part is moving to

Status: **plan**, measured on 2026-12-03 (162 leaves, 32 plain folders; section 7 is the second scan). Nothing
here is moved yet; the tree today is [components.md](components.md) section 3. The rules are the
[component-tree skill](../../.agents/skills/component-tree/SKILL.md); this guide applies them to every part, in the
form of Parnas's *module guide*: for each node its shape, its own code, its parts or members, the evidence, and the
work it needs.

## 1. How the homes were found

From the `#include`s of every leaf (who uses whom), the `apps/` that use a leaf directly, and the class hierarchy:

| What the data says | Home | Rule |
|---|---|---|
| used by exactly one class of its level, and not in that class's header | a **private part** of that class's owner node | R4 |
| used by one class, but its type is in that class's header (`graph.h` includes `pads.h`) | **public part**: the owner either stops showing it (forward declaration, member by pointer) or it is foundation | R4 |
| variants used through one type (a base or interface with two or more implementations, or one and a test fake) | a **member** of that family | R2 |
| used by several unrelated classes, or by a program of `apps/` | the **foundation** of its level | R3 |
| used by nothing in its level, only from above | an **owner at the top** of its level | R5 |

The foundation of a level sits right under the level folder (`app/notice/`, `gui/theme/`); the plain folders that
only grouped leaves by kind (`text`, `model`, `controls`, `frames`, `panes`, …) dissolve (R2).

Kinds of work, each a commit of its own: **M** move only (`git mv` + CMake); **W** the owner wires two parts that used
each other (interface, callback or signal passed in), or stops handing a part out; **F** a family gets its base and its
members a leaf each; **O** a rule written in several places gets one owner and the copies call it (R6); **R** an
abstraction to review (one implementation, no test fake).

The usage data finds the families that exist. A family whose base was never written leaves no inheritance edge, so
section 7 adds the second scan: by the product's own words, by class names and by code smells.

## 2. core

| Node | Shape | Own code | Children | Work |
|---|---|---|---|---|
| `core` | level | `contracts/`: `ExtensionRegistry<T>`, `IModule` | – | **R** `IModule`: only a test implements it, no program uses it |

## 3. pipeline (the model: nearly all of it is foundation, everything above uses it)

| Node | Shape | Own code | Parts / members | Evidence | Work |
|---|---|---|---|---|---|
| `wire` | owner | the JSON the helpers print | `json` | only `wire` uses `json` | ~~M~~ done |
| `actions` | family | base `IAction` (out of `pipeline.h`) | `moveelements`, `disconnect`, `insertfragment` | `GraphEditor` executes every edit as an `IAction` | F: one leaf per action; `EditAction` stays the editor's own |
| foundation | – | – | `files`, `launchtext`, `capstext`, `runtime`, `catalog`, `pads`, `graph`, `names`, `templates`, `nodes`, `pipeline`, `conf` | each has users in two or more levels | ~~M~~ done (out of `text/`, `graph/`, `document/`, `formats/`) |

`pads` is a public part of `graph` (its types are the graph's API) and stays foundation.

## 4. engine

| Node | Shape | Own code | Parts / members | Evidence | Work |
|---|---|---|---|---|---|
| `session` | owner | one plan built and played once | `telemetry` | only `session` uses `telemetry`; `apps/cli` uses `session` | M |
| `gst_engine` | owner (top) | `IExecutionBackend` in process | – | used by `apps/cli` | – |
| `importer` | owner (top) | gps-import | – | used by `apps/cli` | – |
| foundation | – | – | `gstcompat`, `nativepad`, `inspector`, `gst_element_creator`, `builder` | shared, or used by `apps/gst_plugin` | M (out of `gst/`, `builder/`, `run/`) |
| `contracts` | level | `IFactoryInspector`, `IPipelineImporter` | – | – | **R** each has one implementation and no caller uses the interface |

## 5. app

| Node | Shape | Own code | Parts / members | Evidence | Work |
|---|---|---|---|---|---|
| `pipelinecompiler` | owner | the exported `.so` | `modulesource` (owner of `moduletables`, `modulebin`, `moduleabi`, `moduleplugin`), `moduledocs`, `modulebuild` | each used only by its owner | M |
| `controller` | owner | one document | `editsession`, `validationsession` (part `executionbackend`), `runsession`, `templateinstances`, `documentviews`, `launchimport`, `slowwatch`, `documenttiming` | used only inside the document | **W** `Controller` holds its sessions by pointer and shows none of them; `templateinstances`→`editsession`, `documentviews`→`templateinstances`, `validationsession`→`slowwatch` are wired by the controller |
| `components` | family | base `ComponentProvider` | `templatelibrary`, `pluginlibrary` (owner of `pluginscaffolder`, `plugintoolchain`) | the Explorer and the picker list every provider through `ComponentProvider` | F; **W** the plugin dialogs ask `PluginLibrary`, not its scaffolder or toolchain |
| `savetarget` | family | base `SaveTarget` with `SaveResult` | `untitled`, `projectconf`, `librarytemplate` (out of `templatelibrary.h`) | 12 users save through `SaveTarget` | F |
| `mcpservercore` | owner | the JSON-RPC router; registers the tools (absorbs `builtin_tools`) | `tools` family: base `IMcpTool` helpers (`mcp_tool_helpers`), members `catalog_tools`, `pipeline_tools`, `plugin_tools`, `export_tools` | the router calls every tool through `IMcpTool`; the helpers are code all tools share | F, M |
| `mcpbridge` | owner (top) | the live GUI's bridge | – | used by `mainwindow` | – |
| `appservices` | owner | what every document shares | `environmentservice` | only `appservices` uses it | W: public part, shown through `AppServices` only |
| `layout` | – | – | `layoutgraph`, `elkengine`, `layoutrunner`, `boxplacement` → foundation | used by `canvaslayout` and the GUI's template peek | M; **R** `layout::Engine`: one implementation, no fake |
| foundation | – | – | `notice`, `diagnosticlog`, `contract`, `canvasmetrics`, `elementview`, `elementedit`, `buildinfo`, `apppaths`, `pluginpaths`, `settings`, `viewpreferences`, `helperclient`, `startupcheck`, `factorycatalog`, `saveresult`→base, `projectfile`, `versionhistory`, `backupservice`, `pluginspec`, `supportreport`, `mcpaudit`, `mcpclientinstaller`, `outline`, `canvaslayout`, `documentbackup`, `documentsession`, `modulename`, `cescape`, `boundaryports` | each has several users or a program of `apps/` | M |
| `capslabel` | – | – | moves up: a part of `gui`'s `linkitem` | its only user | M |
| `contracts` | level | `IMcpTool`, `IPipelineExporter` | – | – | **R** `IPipelineExporter`: one implementation, only a test uses the interface |

## 6. gui

| Node | Shape | Own code | Parts / members | Evidence | Work |
|---|---|---|---|---|---|
| `mainwindow` | owner (top) | the window | `windowchrome`, `activityrail`, `commandpalette`, `contextmenus`, `notificationoverlay`, `aboutdialog`, `exportdialog`, `onboardingdialog`, `saveflow`, `diskflow`, `templateflow`, `fileoperations` (owner of `pluginstudio`, itself owner of `pluginwizarddialog`, `plugineditorwindow`), `explorer` | each used only by its owner | M |
| `explorer` | owner | the Explorer view | `renamedelegate`; family `explorersource`: base `ExplorerSource`, members `projectsection`, `componentsection` (out of one header) | the view lists its sections through `ExplorerSource` | F; **W** `fileoperations` asks `ExplorerOperations`, not the view's parts |
| `document` | owner | one tab | `canvasscene` (owner of `connectionpreview`, `templateframeitem`, `dragchain`), `canvasview`, `flows` (owner of `panelslot` and the `pages` family), `setuppage`, `updatepanel`, `telemetrypanel`, `validationindicator` (owner of `spinner`) | used by the document; `mainwindow` reaches into them today | **W** `Document` stops handing out its parts (`scene()`, `flows()`, `log()`, …): the window asks the document (39 calls in `mainwindow`, `documenttabs`, `pluginstudio`, `saveflow`) |
| `pages` | family | base `DrawerPage` (out of `drawer.h`) | `capspage` (part `capsfieldeditor`), `pickerpage` (part `factorydelegate`), `propertypage`, `templatepage`, `templateparamspage` | the drawer shows each through `DrawerPage` | F |
| `editors` | family | base `ValueEditor`: a value, its default, reset, `edited` | `propertyeditor`, `capsfieldeditor` | three pages use both the same way | F (new base, code change) |
| `documenttabs` | owner | the tabs | `tabclosebutton` | only user | M |
| `theme` | owner | the colour scheme | `wheelguard` | only user | M |
| foundation | – | – | `icons`, `prompt`, `pipelinefiledialog`, `newprojectdialog`, `canvashost`, `paditem`, `headerbutton`, `elementitem`, `linkitem`, `templatepeek`, `drawer`, `panels`, `logpanel`, `mcpclientbar`, `mcpinspectorpanel`, `commandset`, `diskchange`, `workspace`, `documentregistry`, `explorerentry`, `explorerlook`, `exploreroperations` | each has several users | M |
| `contracts` | level | `IExplorerSource` | – | – | – |

The two open questions of the first scan, "asking the user" and the canvas items, are answered in section 7 (H, I).

## 7. Candidate families: the second scan

Candidates came from three places: the product's vocabulary (what is placed, saved, run, asked, shown), class names
that end alike (`…Flow`, `…Panel`, `…Session`, `…Item`, `…Dialog`), and code smells (Fowler): a `switch` or an `if`
chain on one kind in several functions, the same lines in two files, one change that has to touch several files. Each
candidate was then held to the evidence rule; a rejected one is kept here so that nobody proposes it again.

| # | Candidate | Signal | Evidence found | Outcome | Work |
|---|---|---|---|---|---|
| A | what an Explorer row stands for | `ExplorerEntry::Kind` branched in 5 files; `open`, `nameError`, `rename`, `remove` and `reveal` of `FileOperations` each ask "component or file?" | the component half already has its contract (`ComponentProvider`: `rename`, `remove`, `nameError`, `removalNote`); the file half is written inline, with a `.conf` special case in three of them | **family** `subjects`: base with `open`, `nameError`, `rename`, `remove`, `reveal`; members `file` (a `.conf` adds the manifest and the tab's new target) and `component` (asks its provider) | F, then `FileOperations` has no kind branch |
| B | the AI clients the MCP server registers with | `McpClient` switched in 4 functions of `mcpclientinstaller` (18 places): config path, detection, file format, the extra step after install | the list is open (new clients come); two formats (JSON, TOML) share the writing | **family** `mcpclients`: base with path, detect, format and an install hook (Template Method); members `antigravity`, `claudedesktop`, `claudecode`, `codex` | F |
| K | a box on the canvas | `ElementItem` asks `isTemplate` 14 times: tooltip, header colour, title width, expand button, telemetry labels ("Max …"), hover peek, click | two variants now and a third announced (`nodes.h`: "later a plugin node") | **family** `boxes`: the base draws the box, its pads and properties; members `elementbox`, `templatebox` (Template Method) | F |
| F | the panel pages of a document | the five pages are listed twice (`Document::panelPages()`, `MainWindow::added()`); their title, height and side live in the window | `Panels` takes every page the same way, but what they share is data only | **value type** `PanelPage{widget, title, room, side}`, listed once by `Document` (no base class) | O |
| H | asking the user | `prompt.h` says it is the one way to ask; a file or folder is asked in 9 places three ways (`PipelineFileDialog::choose`, 8 direct `QFileDialog` calls) | tests cannot drive the direct calls; the native-or-widget choice is made once, in one of them | **one owner**: `prompt` asks questions, text, files and folders; every caller goes through it | O |
| E | the window's flows | `DiskFlow`, `SaveFlow`, `FileOperations`, `PluginStudio` hold the same `Workspace&` and `Notifier&` | not used through one type; but a failure is told two ways (`FileOperations`: a dialog, `PluginStudio`: the log and a toast) | **not a family**; telling a failure gets one owner (`Notifier`) | O |
| J | running a CMake build | `modulebuild` and `plugintoolchain` share lines and steps (environment, merged output, exit code) | only `plugintoolchain` says that cmake, pkg-config or the compiler is missing | **one owner** `cmakebuild` in the foundation, used by both | O |
| G | the 2 s grace before a helper is killed | `executionbackend`, `runsession` and `pipeline_tools` each write 2000 ms | one number in three places | **one owner**: `HelperClient` holds the grace | O |
| L | an element's role (source, filter, sink) | worked out from its pads in `nodes.cpp` and again in `pluginlibrary.cpp` | one rule in two places | **one owner**: `nodes` | O |
| C | plugin archetypes | `PluginArchetype` in `pluginspec` (14) and in the wizard (6) | a closed set tied to the SDK; but which option an archetype allows (live, URI protocol, clock sync) is decided in both | **not a family**; `pluginspec` answers which options an archetype allows, the wizard asks | O |
| I | canvas items | `elementitem`, `paditem`, `linkitem`, `templateframeitem` handle hover alike | `ElementItem` and `PadItem` write the same fade animation; the items derive from different Qt bases | **shared part**, not a base: `hoverfade` in the foundation (composition) | O |
| D | notice severity | `NoticeSeverity` switched 3 times in `notificationoverlay` | duration, colour, icon and name of a severity, all in one class | **rejected**: a closed set with one owner, a value table | – |
| S | the document's sessions | `EditSession`, `ValidationSession`, `RunSession` | different jobs; nobody uses them through one type (finding G is their only shared rule) | **rejected** | – |
| P | dialogs | `AboutDialog`, `ExportDialog`, `OnboardingDialog`, … | the same Qt base, nothing else shared | **rejected** (logical cohesion) | – |
| T | canvas hosts | `PadHost`, `LinkHost`, `DragHost`, `BoxHost`, `FrameHost` | narrow role interfaces of one implementer (`CanvasScene`) for dependency inversion | **rejected** as a family; kept as they are (R5) | – |

Duplicated code across files was measured (6 equal lines): only J was found, so the earlier one-owner work holds.

## 8. Order of work

Each step builds and passes the tests on its own; moves and code changes never share a commit.

1. ~~**Tools**~~ done: `check_architecture.py` refuses a new sibling use; the 103 found on 2026-12-03 are listed in
   `scripts/architecture_siblings.txt`, which only shrinks (like the cycle list). A part used from outside its owner
   does not compile once it sits under `PARTS`.
2. **Moves (M)**, one level per commit, bottom up: ~~`pipeline`~~ (done), `engine`, `app`, `gui`. The plain folders go away;
   targets keep their names where CMake allows, so users' `DEPS` change as little as possible.
3. **Families (F)**, one per commit: `actions`, `savetarget`, `components`, `tools`, `pages`, `explorersource`,
   then the new ones: `editors`, `subjects` (A), `mcpclients` (B), `boxes` (K).
4. **One owner (O)**, one rule per commit: H, E, J, G, L, C, F, I (section 7).
5. **Wiring (W)**, one owner per commit: `Controller`, `Document`, `AppServices`, `PluginLibrary`, `Explorer`.
6. **Reviews (R)**: keep an interface only with a second implementation, a test fake, or an inverted dependency;
   otherwise the class is used directly.
7. The list of 1. is empty: `check_architecture.py` refuses any sibling use. Then the test tree (components.md
   section 5, step 8).
