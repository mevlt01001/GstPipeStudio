# Component map (proposal, not applied yet)

Status: **draft for review**. Nothing in the code has moved. This file is the plan the code will follow once it is
approved; the measurements in section 2 are from the tree as it is on 2026-12-02.

## 1. The rules

1. **A leaf is one component**: one job, said in one sentence. A component is a `.h` with its `.cpp` (Lakos), its own test
   and its own CMake target. "Smallest meaningful" means one job, not one function: a leaf that needs "and" to say
   what it does is split; a leaf that cannot be used without its sibling is merged with it.
2. **A node is a folder of leaves and nodes** with a `mainlib`: an `INTERFACE` CMake target that only links its children.
   It has no code of its own. A user links the `mainlib` of a node to get all of it, or one leaf to get just that leaf.
3. **Dependencies only go down or sideways to an earlier sibling.** A leaf may use leaves of lower levels and earlier
   siblings in its own node; it never uses its parent's `mainlib`, a later sibling or anything above. No cycle at any
   level: between leaves, between nodes, between levels. `scripts/check_architecture.py` enforces it for every node,
   not only between the 8 levels as today.
4. **One rule, one owner, no exceptions.** When a rule needs a special case, the rule measures the wrong thing; the
   owner is rewritten so the case falls out of it. Example (section 5): "unsaved" is "what Save would write differs
   from what the file holds", not "the undo counter moved, except for an empty untitled canvas".
5. **Tests follow the tree.** A leaf's test is labelled with its path (`gui.canvas.items.link`). `ctest -L '^gui\.canvas'`
   tests a whole node. A change is tested by its leaf and by every leaf that depends on it (above it), found by
   `scripts/affected_tests.py` from the diff; what it depends on (below it) needs no new test run.

## 2. What the tree is today (measured)

- 312 source files, **172 components**; the 8 levels exist and their direction is checked.
- `gps_gui` and `gps_application` are **one library each** (59 components each). The GUI and app tests live in one
  folder at the top (`src/gui/tests`); four of its programs build a whole `MainWindow` (95 times in all, 64 of them in
  `widgets_test`), so a one-line change in `linkitem.cpp` reruns about 8 minutes of GUI tests.
- **7 cycles between components** (they cannot become separate targets until they are broken):

| # | Cycle | Why | Break |
|---|---|---|---|
| C1 | `graph` ↔ `pipeline` ↔ `templates` | `graph.cpp` includes the document and the template rules | Graph is the bottom: it knows no document; templates and the document use it |
| C2 | `element` ↔ `port` (sdk/element) | an element owns its ports, every port calls its element's virtuals | **one component** (decided): an interface between them would break the SDK's ABI for every built plugin; `check_architecture.py` groups the two files |
| C3 | `canvasscene` ↔ `elementitem`, `paditem`, `linkitem`, `templateframeitem` | items call their scene back | items talk to a narrow `CanvasHost` interface; the scene implements it |
| C4 | `controller` ↔ `canvaslayout` ↔ `documentviews` ↔ `templateinstances` | the parts reach back into the controller | each part gets what it needs passed in; the controller only composes them |
| C5 | `savetarget` ↔ `appservices` ↔ `templatelibrary` ↔ `pluginlibrary` ↔ `componentprovider` | a save target knows the template library; services own everything | the library template's target moves to the template library; nobody below the top includes `appservices` |
| C6 | `mainwindow` ↔ `fileoperations` ↔ `saveflow` ↔ `pluginstudio` ↔ `explorer` | the flows call the window, the window owns the flows | the flows get the narrow things they use (tabs, prompt, panels), not the window |
| C7 | `document` ↔ `documentregistry` | the registry calls documents back | the registry reports changes by signal; the document listens |

- **13 cycles between sibling modules** that the level check does not see: in level 5, `services` ↔ `controller`,
  `persistence`, `plugins`, `mcp`; `persistence` ↔ `plugins`; in level 6, `shell` ↔ `canvas`, `explorer`, `pages`,
  `widgets`; in level 3, `gstwrapper` ↔ `inspector`. Most come from a few shared leaves living too high:
  `theme`/`icons` and `drawer` in `gui/shell`, `apppaths` and `appservices` in `app/services`.
- **Oversized components** (more than one job): `pipelinecompiler` 1403 lines, `element` 1419 and `port` 1413
  (sdk), `graph` 1136, `mainwindow` 1121, `controller` 1063, `canvasscene` 688, `builder` 674, `pluginlibrary` 622,
  `explorer` 597. Their split is part of the tree below (leaves marked *split*).

## 3. The tree

Numbers are paths; `mainlib` is implied in every node and not repeated. Each leaf: name — job — today's source.

```
gps
├── 1 core                         pure C++17 contracts every level may use
│   ├── 1.1 registry               a typed registry extensions add themselves to              ← core/contracts/extension_registry
│   └── 1.2 module                 what a loadable module declares                            ← core/contracts/imodule
├── 2 pipeline                     the authored pipeline, pure C++17 (no Qt, no GStreamer)
│   ├── 2.1 text                   formats with no model in them
│   │   ├── 2.1.1 json             the smallest JSON reader and writer                        ← pipeline/json
│   │   ├── 2.1.2 files            the one way to write a file and to turn a name into one    ← pipeline/files
│   │   └── 2.1.3 capstext         the caps text a user's choice becomes                      ← pipeline/capstext
│   ├── 2.2 runtime                what a validation or a run reports (pads, caps, samples)   ← pipeline/runtime
│   ├── 2.3 graph                  the user's decisions as data
│   │   ├── 2.3.1 model            elements, links and finding them                           ← graph (split)
│   │   ├── 2.3.2 pads             pad identities and request-pad numbering                   ← graph (split)
│   │   ├── 2.3.3 rules            what a graph must satisfy: no cycle, tracked parts, levels ← graph (split)
│   │   ├── 2.3.4 edits            every edit: add, link, set, delete, splice, queue          ← graph (split)
│   │   └── 2.3.5 names            the names a user reads instead of identities               ← pipeline/names
│   ├── 2.4 templates              template copies inside a graph: place, members, params     ← pipeline/templates
│   ├── 2.5 catalog                what the registry tells about factories, as data           ← pipeline/catalog
│   ├── 2.6 document               one pipeline being edited
│   │   ├── 2.6.1 editor           drafts, undo/redo and the content state of a graph         ← pipeline/pipeline (split)
│   │   ├── 2.6.2 pads             the pads an element shows: templates + the last report     ← pipeline/pipeline (split: padsOf)
│   │   ├── 2.6.3 nodes            what a canvas places as one thing, and its shape           ← pipeline/nodes
│   │   └── 2.6.4 actions          named edits (IAction) the editor executes                  ← pipeline/actions
│   └── 2.7 formats                the graph written down
│       ├── 2.7.1 conf             the .conf text of a graph                                  ← pipeline/conf
│       └── 2.7.2 wire             the JSON the helper programs print                         ← pipeline/wire
├── 3 sdk                          standalone, no Qt, no src/ headers
│   ├── 3.1 element                writing a GstElement in C++
│   │   ├── 3.1.1 register         the plugin entry, the element interface and its driver     ← register, interface, driver
│   │   ├── 3.1.2 values           caps, properties and metadata                              ← caps, property, meta
│   │   ├── 3.1.3 memory           buffers, allocation, byte streams                          ← buffer, allocation, byte_stream
│   │   ├── 3.1.4 timing           clock and barrier                                          ← clock, barrier
│   │   ├── 3.1.5 media            audio, video and DeepStream helpers                        ← audio, video, deepstream
│   │   ├── 3.1.6 element          the element base with its ports: one component, each needs
│   │   │                          the other (split inside by concern, not by file)           ← element + port
│   │   └── 3.1.7 archetypes       ready element shapes (filter, source, sink)                ← archetypes
│   └── 3.2 runtime                loading an exported pipeline (.so)
│       ├── 3.2.1 abi              the C ABI of an exported module                            ← runtime/abi
│       └── 3.2.2 loader           dlopen and run it                                          ← runtime/pipeline
├── 4 engine                       GStreamer, no Qt
│   ├── 4.1 contracts              what the engine offers the levels above                    ← engine/contracts
│   ├── 4.2 gst                    the GStreamer toolkit every engine part shares
│   │   ├── 4.2.1 compat           calls that changed in 1.20, for 1.16 and up                ← gstcompat
│   │   ├── 4.2.2 nativepad        a native pad named in Graph terms                          ← nativepad
│   │   └── 4.2.3 creator          making an element from a factory with its properties       ← gst_element_creator
│   ├── 4.3 inspector              the registry as catalog data (gps-inspect)                 ← inspector
│   ├── 4.4 builder                a Graph built into a GstBin
│   │   ├── 4.4.1 build            elements, links, request and dynamic pads                  ← builder (split)
│   │   ├── 4.4.2 ends             temporary ends on free pads and the report they give      ← builder (split)
│   │   └── 4.4.3 engine           validation of a plan (gps-update)                          ← gst_engine
│   ├── 4.5 run                    running a built pipeline
│   │   ├── 4.5.1 telemetry        samples from pads while it runs                            ← telemetry
│   │   └── 4.5.2 session          run to EOS or error, with or without telemetry             ← session
│   └── 4.6 importer               a gst-launch description read into a Graph                 ← importer
├── 5 app                          use cases, Qt Core/Gui/Network, no widgets
│   ├── 5.1 contracts              IMcpTool, IPipelineExporter                                ← app/contracts
│   ├── 5.2 model                  value types every use case shares
│   │   ├── 5.2.1 notice           a message for the user, and the diagnostic log bus         ← notice, diagnosticlog
│   │   ├── 5.2.2 contract         pipeline types as the app names them, std↔Qt text          ← contract
│   │   ├── 5.2.3 views            what the canvas shows: element/link views, box metrics     ← elementview, canvasmetrics, capslabel
│   │   ├── 5.2.4 edits            what a form hands back                                     ← elementedit
│   │   └── 5.2.5 build            version and build facts                                    ← buildinfo
│   ├── 5.3 paths                  the per-user folders                                       ← services/apppaths (moved down)
│   ├── 5.4 settings               what is remembered between starts, and view preferences    ← persistence/settings, services/viewpreferences
│   ├── 5.5 helpers                the gps-* programs, asked and answered
│   │   ├── 5.5.1 client           one asynchronous helper call                               ← helperclient
│   │   ├── 5.5.2 startup          the first-run GStreamer check                              ← startupcheck, environmentservice
│   │   ├── 5.5.3 catalog          the factories of this installation, kept for the session   ← factorycatalog
│   │   └── 5.5.4 execution        validation timing, slowness, the execution backend         ← executionbackend, slowwatch, documenttiming
│   ├── 5.6 layout                 nice alignment
│   │   ├── 5.6.1 graph            what a layout engine is asked and answers                  ← layoutgraph
│   │   ├── 5.6.2 elk              ELK in QuickJS                                             ← elkengine
│   │   ├── 5.6.3 runner           layouts on their own thread                                ← layoutrunner
│   │   └── 5.6.4 placement        room for a new box                                         ← boxplacement
│   ├── 5.7 files                  what a document is saved to
│   │   ├── 5.7.1 project          a project folder and its .gpsproj                          ← projectfile
│   │   ├── 5.7.2 versions         earlier versions of a file                                 ← versionhistory
│   │   ├── 5.7.3 backup           hot-exit backups                                           ← backupservice
│   │   └── 5.7.4 target           file and untitled targets, and what a save answers         ← savetarget (split), saveresult
│   ├── 5.8 components             what can be placed besides one element
│   │   ├── 5.8.1 provider         the provider contract                                      ← componentprovider
│   │   ├── 5.8.2 templates        the template library and its save target                   ← templatelibrary (+ its target from savetarget)
│   │   └── 5.8.3 plugins          custom plugins
│   │       ├── 5.8.3.1 spec       a plugin's specification                                   ← pluginspec
│   │       ├── 5.8.3.2 paths      where plugins and their binaries live                      ← pluginpaths
│   │       ├── 5.8.3.3 scaffold   a new plugin's source tree                                 ← pluginscaffolder
│   │       ├── 5.8.3.4 toolchain  building and loading one                                   ← plugintoolchain
│   │       └── 5.8.3.5 library    the plugins as a component provider                        ← pluginlibrary (split)
│   ├── 5.9 document               one open document's use cases
│   │   ├── 5.9.1 edits            the one way a document changes, and its save point         ← editsession
│   │   ├── 5.9.2 validation       asking gps-update after an edit                            ← validationsession
│   │   ├── 5.9.3 run              gps-run / gps-monitor for one document                     ← runsession
│   │   ├── 5.9.4 outline          what the canvas draws as one box                           ← outline
│   │   ├── 5.9.5 templates        the template copies on its canvas                          ← templateinstances
│   │   ├── 5.9.6 layout           nice alignment of its canvas                               ← canvaslayout
│   │   ├── 5.9.7 views            what the canvas and the drawer show                        ← documentviews
│   │   ├── 5.9.8 backup           its hot-exit backup                                        ← documentbackup
│   │   └── 5.9.9 controller       the parts composed: edit, open/save, templates             ← controller (split)
│   ├── 5.10 compiler              a pipeline exported as a .so
│   │   ├── 5.10.1 names           module name rules                                          ← pipelinecompiler (split)
│   │   ├── 5.10.2 sources         the generated C++, CMake and docs                          ← pipelinecompiler (split)
│   │   └── 5.10.3 build           running the build                                          ← pipelinecompiler (split)
│   ├── 5.11 mcp                   the AI tool server
│   │   ├── 5.11.1 audit           every request and answer, logged                           ← mcpaudit
│   │   ├── 5.11.2 tools           catalog, pipeline, plugin, export tools and their helpers  ← mcp/tools/*
│   │   ├── 5.11.3 server          JSON-RPC routing over the tools                            ← mcpservercore
│   │   ├── 5.11.4 bridge          the live window reached from gps-mcp                       ← mcpbridge
│   │   └── 5.11.5 clients         registering gps-mcp with AI clients                        ← mcpclientinstaller
│   └── 5.12 services              the process composed: shared services, document sessions, support report
│                                                                                              ← appservices, documentsession, supportreport
├── 6 gui                          Qt Widgets
│   ├── 6.1 style                  colours, the style sheet and the icon set                  ← shell/theme, shell/icons, widgets/wheelguard (moved down)
│   ├── 6.2 controls               small reusable widgets
│   │   ├── 6.2.1 basics           spinner, tab close button, prompt, the file dialog         ← spinner, tabclosebutton, prompt, pipelinefiledialog
│   │   ├── 6.2.2 editors          one property, one caps field                               ← propertyeditor, capsfieldeditor
│   │   └── 6.2.3 lists            the element row look                                       ← factorydelegate
│   ├── 6.3 canvas
│   │   ├── 6.3.1 host             what an item may ask its scene (breaks C3)                 ← new
│   │   ├── 6.3.2 items            pad, element, link, template frame, header button, wire    ← paditem, elementitem, linkitem, templateframeitem, headerbutton, connectionpreview
│   │   ├── 6.3.3 scene            the scene built from the views; live drag; telemetry       ← canvasscene (split)
│   │   ├── 6.3.4 view             zoom, pan, grid                                            ← canvasview
│   │   └── 6.3.5 peek             a quick look inside a template                             ← widgets/templatepeek
│   ├── 6.4 drawer                 the drawer and its pages
│   │   ├── 6.4.1 frame            the drawer and a panel slot                                ← shell/drawer, shell/panelslot
│   │   └── 6.4.2 pages            picker, properties, caps, template, params, setup          ← pages/*
│   ├── 6.5 panels                 log, validation, live metrics, status, toasts, MCP         ← logpanel, updatepanel, telemetrypanel, validationindicator, notificationoverlay, mcpinspectorpanel, mcpclientbar
│   ├── 6.6 dialogs                about, export, new project, tour, palette, plugin wizard/editor
│   ├── 6.7 explorer               entry, look, sections, the view                            ← explorer/*
│   ├── 6.8 chrome                 the command bar, the rail, the dock panels                 ← windowchrome, activityrail, shell/panels
│   ├── 6.9 document               a tab: canvas + drawer + flows; the tabs; file watching    ← document, documentregistry, documenttabs, flows, contextmenus, commandset
│   └── 6.10 window                the main window composed
│       ├── 6.10.1 files           open, rename, delete, save, the plugin studio              ← fileoperations, saveflow, pluginstudio
│       └── 6.10.2 main            commands, menus, MCP and status wiring                     ← mainwindow (split)
└── 7 apps                         composition roots, no logic
    ├── 7.1 studio                 gstpipestudio
    ├── 7.2 cli                    gps-inspect, gps-update, gps-run, gps-monitor, gps-import
    ├── 7.3 mcp                    gps-mcp
    └── 7.4 gst_plugin             the gpsconf GStreamer plugin
```

## 4. Build and test shape

- Folder per node, `include/ src/ tests/` per leaf: `src/gui/canvas/items/link/{include,src,tests}`. Headers keep their
  names, so `#include "linkitem.h"` does not change; the target's include directory carries it.
- Targets: `gps_gui_canvas_items_link` (leaf, static), `gps_gui_canvas_items` and `gps_gui_canvas` (`INTERFACE` mainlibs).
  Today's `gps_gui` and `gps_application` stay as the level mainlibs, so nothing outside has to change at once.
- Tests: `link_test` labelled `gui.canvas.items.link`. GUI tests that need a whole window stay in `6.10` and shrink
  as their checks move down to the leaf they test.
- `scripts/affected_tests.py`: changed files → their leaves → every leaf above that depends on them → the labels to
  run. `scripts/check_architecture.py` gains: no cycle at any node, every leaf has a test, no include of a parent's
  or a later sibling's headers.

## 5. Order of work (each step leaves every test green)

1. **This map**, reviewed and corrected together. Nothing moves before it is approved.
2. **The tools first**: `affected_tests.py` and the stricter `check_architecture.py` (reporting the current cycles,
   not failing yet).
3. **Break the cycles** C1–C7 and the sibling-module cycles, one per change, behaviour unchanged.
4. **Move files into the tree**, one node per change, moves only (`git mv`, no logic in the same commit).
5. **Split the oversized leaves**, one per change, with their tests moved down to them.
6. **Rewrite rules that carry exceptions**, starting with "unsaved" (5.9.1): compare what Save would write with what
   the file holds; the untitled-empty case then needs no special code.
