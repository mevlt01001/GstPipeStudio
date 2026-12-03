# Module guide: the tree every part is moving to

Status: **plan**, measured on 2026-12-03 (162 leaves, 32 plain folders). Nothing here is moved yet; the tree today is
[components.md](components.md) section 3. The rules are the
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
members a leaf each; **R** an abstraction to review (one implementation, no test fake).

## 2. core

| Node | Shape | Own code | Children | Work |
|---|---|---|---|---|
| `core` | level | `contracts/`: `ExtensionRegistry<T>`, `IModule` | – | **R** `IModule`: only a test implements it, no program uses it |

## 3. pipeline (the model: nearly all of it is foundation, everything above uses it)

| Node | Shape | Own code | Parts / members | Evidence | Work |
|---|---|---|---|---|---|
| `wire` | owner | the JSON the helpers print | `json` | only `wire` uses `json` | M |
| `actions` | family | base `IAction` (out of `pipeline.h`) | `moveelements`, `disconnect`, `insertfragment` | `GraphEditor` executes every edit as an `IAction` | F: one leaf per action; `EditAction` stays the editor's own |
| foundation | – | – | `files`, `launchtext`, `capstext`, `runtime`, `catalog`, `pads`, `graph`, `names`, `templates`, `nodes`, `pipeline`, `conf` | each has users in two or more levels | M (out of `text/`, `graph/`, `document/`, `formats/`) |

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

Open checks in `gui` (evidence first, no empty base): whether `prompt`, `pipelinefiledialog` and `newprojectdialog`
share code as "asking the user" (then family `ask`); whether the canvas items share code beyond `canvashost.h`
(then family `items` with a base).

## 7. Order of work

Each step builds and passes the tests on its own; moves and code changes never share a commit.

1. **Tools**: `check_architecture.py` reports sibling uses and parts used from outside, as a list that only shrinks
   (like the cycle list), so no new violation can enter while the rest is done.
2. **Moves (M)**, one level per commit, bottom up: `pipeline`, `engine`, `app`, `gui`. The plain folders go away;
   targets keep their names where CMake allows, so users' `DEPS` change as little as possible.
3. **Families (F)**, one per commit: `actions`, `savetarget`, `components`, `tools`, `pages`, `explorersource`,
   then the new `editors` base.
4. **Wiring (W)**, one owner per commit: `Controller`, `Document`, `AppServices`, `PluginLibrary`, `Explorer`.
5. **Reviews (R)**: keep an interface only with a second implementation, a test fake, or an inverted dependency;
   otherwise the class is used directly.
6. The list of 1. is empty: `check_architecture.py` refuses any sibling use. Then the test tree (components.md
   section 5, step 8).
