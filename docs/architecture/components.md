# Component map

Status: **applied** on 2026-12-02. The levels sit right under the repository root (`core`, `pipeline`, `engine`, `app`,
`gui`, next to `sdk` and `apps`); every level is a tree of components, one folder and CMake target per component and a
mainlib per node; there is no dependency cycle left at any level. Section 3 is generated from the
folders: `scripts/component_tree.py` prints it, so after a change to the tree, paste its output here.

## 1. The rules

1. **A leaf is one component**: one job, said in one sentence. A component is a `.h` with its `.cpp` (Lakos), its own test
   and its own CMake target. "Smallest meaningful" means one job, not one function: a leaf that needs "and" to say
   what it does is split; a leaf that cannot be used without its sibling is merged with it.
2. **A node is a folder of leaves and nodes** with a `mainlib`: an `INTERFACE` CMake target that only links its children.
   It has no code of its own. A user links the `mainlib` of a node to get all of it, or one leaf to get just that leaf.
3. **Dependencies only go down or sideways to an earlier sibling.** A leaf may use leaves of lower levels and earlier
   siblings in its own node; it never uses its parent's `mainlib`, a later sibling or anything above. No cycle at any
   level: between leaves, between nodes, between levels. `scripts/check_architecture.py` enforces it for every component, every
   folder and every node.
4. **One rule, one owner, no exceptions.** When a rule needs a special case, the rule measures the wrong thing; the
   owner is rewritten so the case falls out of it. Example (section 5): "unsaved" is "what Save would write differs
   from what the file holds", not "the undo counter moved, except for an empty untitled canvas".
5. **Tests follow the tree.** A leaf's test is labelled with its path (`gui.canvas.items.link`). `ctest -L '^gui\.canvas'`
   tests a whole node. A change is tested by its leaf and by every leaf that depends on it (above it), found by
   `scripts/affected_tests.py --run` from the diff; what it depends on (below it) needs no new test run.

## 2. What was found, and how it was solved

Measured on 2026-12-02 before any change: 312 source files, 172 components; `gps_gui` and `gps_application` were one
library of 59 components each, and four GUI test programs built a whole `MainWindow` (95 times).

| # | Cycle | Solved by |
|---|---|---|
| C1 | `graph` ↔ `pipeline` ↔ `templates` | containment (`groupOf`, `isInside`) and `subgraph` are the graph's own questions |
| C2 | `element` ↔ `port` (sdk/element) | **one component** by decision: each needs the other, an interface between them would break the SDK's ABI |
| C3 | canvas scene ↔ its items | items talk to narrow hosts (`canvashost.h`); a dropped pad asks the canvas what is under it |
| C4 | controller ↔ layout ↔ views ↔ template copies | template copies take outline and names from their owners; layout asks a `LayoutDocument` |
| C5 | save target ↔ services ↔ libraries | the library template's target lives with the library; `AppServices::targetFor` turns a session key into a target |
| C6 | main window ↔ file flows ↔ Explorer | the flows ask `Workspace` and `Notifier`; the Explorer asks `ExplorerOperations` |
| C7 | `document` ↔ `documentregistry` | `DiskChange` in a header of its own |
| hidden | `.conf` members of `Graph` in `conf.cpp`, `update()`/`run()` of `builder.h` in `session.cpp` | `conf.h` and `session.h`; the check now refuses a member or a source away from its own header |
| modules | 13 between sibling modules | the moves into the tree below: shared leaves sit low, users above them |

## 3. The tree

```
gps  (the repository root; the programs of apps/ sit above it)
├── 1 core
├── 2 pipeline
│   ├── 2.1 text
│   │   ├── 2.1.1 json                           the smallest JSON writer and reader that do the job
│   │   └── 2.1.2 files                          the one way the application writes a file, and the one way it turns a name into a file name
│   ├── 2.2 runtime                              what a validation or a run reports: every pad with its caps, element diagnostics, run results and telemetry samples (SPEC 7)
│   ├── 2.3 capstext                             the caps text the user's choice becomes (SPEC 4.6)
│   ├── 2.4 graph
│   │   ├── 2.4.1 graph                          the user's decisions as data, and every rule that edits them (SPEC 3 and 4)
│   │   └── 2.4.2 names                          every name the user reads instead of an identity: an element ("filesrc 2"), a pad ("filesrc 2.video_0"), a template copy (the name of the template it is a copy of) and a parameter ("filesrc 2.location")
│   ├── 2.5 templates                            template instances inside a Graph: placing a library template, membership, parameters, the template an instance would save to the library, and the fingerprint that tells whether its content changed since the last sync
│   ├── 2.6 catalog                              what the GStreamer registry tells about element factories (SPEC 7), as plain data
│   ├── 2.7 document
│   │   ├── 2.7.1 pipeline                       one pipeline being edited: Pipeline owns the committed Graph and its revisions, GraphEditor drafts, commits, undoes and redoes, and an ExecutionPlan is what one validation or run executes
│   │   ├── 2.7.2 nodes                          what is placed on a canvas as one thing (an element or a template copy; later a plugin node) and its shape: the pads it shows to the outside, which of them are free, and whether it starts, passes on or ends a stream
│   │   └── 2.7.3 actions                        named edits (IAction) the GraphEditor executes as one undo step: move elements, disconnect, insert a fragment
│   └── 2.8 formats
│       ├── 2.8.1 conf                           the .conf files of a Graph (SPEC 3): reading the text, the project form with its templates/ folder, and files
│       └── 2.8.2 wire                           the JSON the helper programs print and the GUI reads (SPEC 7)
├── 3 engine
│   ├── 3.1 gst
│   │   ├── 3.1.1 gstcompat                      the two GStreamer calls that appeared in 1.20; older GStreamer (1.16 and up) gets the old equivalents
│   │   └── 3.1.2 nativepad                      how a native GstPad is named in Graph terms (Connection in graph.h)
│   ├── 3.2 inspector                            what the GStreamer registry knows about elements, as the plain structs of catalog.h (SPEC 7, gps-inspect)
│   ├── 3.3 builder
│   │   ├── 3.3.1 gst_element_creator            Single-Responsibility class that instantiates GStreamer elements, validates & applies properties, resolves Always/Request/Sometimes pads, and wraps a Graph as a GstBin element
│   │   └── 3.3.2 builder                        builds a Graph natively into a GstBin, and the two things done with it: update() (SPEC 5: temporary ends, read every caps) and run() (SPEC 6: the real thing)
│   ├── 3.4 run
│   │   ├── 3.4.1 telemetry                      live samples from a running pipeline's pads (processing time, drop rate, age, queue level), never changing a buffer or the graph
│   │   └── 3.4.2 session                        a plan built and played once: update() validates it with temporary ends on its free pads and reports every pad (gps-update), run() plays it to the end, with or without live telemetry (gps-run, gps-monitor)
│   ├── 3.5 gst_engine                           the native execution backend: validates or runs an ExecutionPlan in this process with GStreamer (gps-update)
│   └── 3.6 importer                             a gst-launch description read into a Graph: parsed by GStreamer, then its elements, properties and linked pads (gps-import)
├── 4 app
│   ├── 4.1 model
│   │   ├── 4.1.1 notice                         a message for the user: its severity, title and detail, and whether the log holds more
│   │   ├── 4.1.2 diagnosticlog                  structured application-wide diagnostic log bus segmented by channel
│   │   ├── 4.1.3 contract                       the Pipeline contract types as the GUI names them, and the conversions between std and Qt text
│   │   ├── 4.1.4 canvasmetrics                  the size of an element box
│   │   ├── 4.1.5 elementview                    what the canvas shows of one element, worked out by the Controller (SPEC 8)
│   │   ├── 4.1.6 capslabel                      how caps are written on a link: "mediatype=video/x-raw · width=640 · …". The link draws it, the layout measures it to leave room for it
│   │   ├── 4.1.7 elementedit                    what a properties page hands to the Controller
│   │   └── 4.1.8 buildinfo                      what this build is: its version, revision and channel, and the window title and settings name they make
│   ├── 4.2 paths
│   │   ├── 4.2.1 apppaths                       the one owner of the per-user folders, by the platform's rules (QStandardPaths: XDG base directories on Linux, AppData on Windows, Application Support on macOS)
│   │   └── 4.2.2 pluginpaths                    where the custom plugins and their built libraries live, and the GStreamer search path that includes them
│   ├── 4.3 layout
│   │   ├── 4.3.1 layoutgraph                    what a layout engine is asked and what it answers
│   │   ├── 4.3.2 elkengine                      layout::Engine on ELK Layered (Eclipse Layout Kernel, elkjs) running inside QuickJS. ELK places boxes in columns with as few crossings as it can find, keeps ports where the boxes draw their pads, lays out every frame with the same rules, and routes links around boxes as curves or right-angle lines
│   │   ├── 4.3.3 layoutrunner                   runs a layout::Engine on its own thread, so the window never waits for a layout
│   │   └── 4.3.4 boxplacement                   pixel collision avoidance for newly placed elements and inserted queues
│   ├── 4.4 settings
│   │   ├── 4.4.1 settings                       the one owner of what the application remembers between starts (QSettings)
│   │   └── 4.4.2 viewpreferences                how every canvas of the process looks and moves: the link style, automatic alignment (both remembered) and moving connected elements together (this session only)
│   ├── 4.5 helpers
│   │   ├── 4.5.1 helperclient                   one asynchronous call of a helper program (gps-inspect, gps-update, gps-run, gps-monitor)
│   │   ├── 4.5.2 startupcheck                   the first-run check (UI_RULES 3.5)
│   │   ├── 4.5.3 factorycatalog                 what this installation's GStreamer offers, asked from gps-inspect once and kept for the session: the factory list, each factory's full information on first use, and the factories that can follow some caps
│   │   ├── 4.5.4 environmentservice             the GStreamer check of the process (StartupCheck): run when the window opens and again on Retry, never per tab
│   │   ├── 4.5.5 documenttiming                 the timings one document's validation uses (delays and timeouts), read from the environment
│   │   ├── 4.5.6 slowwatch                      decides when a validation is "slow": the first question comes after 2 s, every Wait adds 15 s
│   │   └── 4.5.7 executionbackend               validation and runs in a helper process (gps-update, gps-run): a plugin that crashes takes the helper down, not the window
│   ├── 4.6 files
│   │   ├── 4.6.1 saveresult                     what a write answers, whoever made it: written or not, where, and why not in the user's words
│   │   ├── 4.6.2 projectfile                    a project is a folder: its confs, and one <folder name>.gpsproj that knows all of them and the templates they use with the revision each holds (TEMPLATE_PLAN D23, D25, like a .sln)
│   │   ├── 4.6.3 versionhistory                 earlier versions of a file, kept next to it in a hidden folder (TEMPLATE_PLAN D20, D25): before a save overwrites a file, the file as it was goes to <folder>/.gpsstudio/history/<file name>/<time>.conf
│   │   ├── 4.6.4 backupservice                  hot exit: the unsaved content of the open tabs, kept in AppPaths::backups() so that quitting asks nothing and a crash loses about a second of work
│   │   └── 4.6.5 savetarget                     what a document is saved to
│   ├── 4.7 components
│   │   ├── 4.7.1 componentprovider              what can be placed on a canvas besides a single GStreamer element: the template library now, a library of custom element plugins later
│   │   ├── 4.7.2 templatelibrary                the user's saved multi-element presets ("templates"): one .conf per template in the template directory
│   │   ├── 4.7.3 pluginspec                     a custom plugin's specification: its archetype, pads, caps, input, coordination and properties
│   │   ├── 4.7.4 pluginscaffolder               a custom plugin's sources made from its specification: the C++ file, its CMake, the AI prompt, and updates of the regions the specification owns
│   │   ├── 4.7.5 plugintoolchain                building a custom plugin and loading it: the compiler run, its diagnostics and the result
│   │   └── 4.7.6 pluginlibrary                  the custom plugins as a component provider: create, build, edit, import and export them, and their build state
│   ├── 4.8 process
│   │   ├── 4.8.1 supportreport                  "Request support" (UI_RULES 3.3): builds a prefilled GitHub issue and opens it in the browser
│   │   ├── 4.8.2 mcpaudit                       process-safe persistent audit log for every MCP request and response, with live file watching
│   │   └── 4.8.3 appservices                    what every document of the process shares, owned by GstPipeStudio: the GStreamer check, the factory catalog (one gps-inspect for all tabs), the component providers (the template library, the plugins), the view preferences and the hot-exit backups
│   ├── 4.9 document
│   │   ├── 4.9.1 editsession                    the one way a document changes
│   │   ├── 4.9.2 validationsession              the validation of one document by gps-update
│   │   ├── 4.9.3 runsession                     the pipeline of one document running: by gps-run, or with live metrics by gps-monitor
│   │   ├── 4.9.4 outline                        what the canvas draws as one box, worked out once for a plan and the set of expanded template copies: an element on its own, or a collapsed copy holding all its members; and the frames of the expanded copies around them
│   │   ├── 4.9.5 templateinstances              the template copies on one document's canvas, like modules a file imports from the library: which are expanded, which are being edited (their changes go to the library as the template's next revision), which differ from their template (the window asks what that means, once) and which the library has newer revisions of (offered once per revision)
│   │   ├── 4.9.6 canvaslayout                   nice alignment: one rule that places every box on the canvas
│   │   ├── 4.9.7 documentviews                  what the canvas and the drawer show of one document, read from its plan, its last validation and the catalog: the boxes (an element, a collapsed template copy), the frames of expanded copies, the links, the places a free src pad can go
│   │   ├── 4.9.8 controller                     one document: its plan (gps::Pipeline), what it is saved to (SaveTarget), and the sessions that work on it
│   │   └── 4.9.9 documentbackup                 the hot-exit backup of one document
│   ├── 4.10 compiler
│   │   └── 4.10.1 pipelinecompiler              a pipeline exported as a standalone shared library (.so) on the runtime SDK: its name rules, generated sources and build
│   ├── 4.11 mcp
│   │   ├── 4.11.1 tools
│   │   │   ├── 4.11.1.1 mcp_tool_helpers        Shared inline JSON/serialization helpers for IMcpTool implementations
│   │   │   ├── 4.11.1.2 catalog_tools           MCP tools for element discovery and studio manual
│   │   │   ├── 4.11.1.3 pipeline_tools          MCP tools for reading, editing, validating, and probing pipelines
│   │   │   ├── 4.11.1.4 plugin_tools            MCP tools for listing, scaffolding, editing, and building custom element_sdk plugins
│   │   │   ├── 4.11.1.5 export_tools            MCP tools for exporting compiled pipeline .so modules and host integration prompts
│   │   │   └── 4.11.1.6 builtin_tools           Registers built-in IMcpTool implementations into an ExtensionRegistry
│   │   ├── 4.11.2 mcpservercore                 JSON-RPC 2.0 + MCP (2024-11-05 / 2025-03-26) router with mandatory audit logging, supporting both Live GUI Proxy mode (via live.sock) and Headless in-process Controller mode
│   │   ├── 4.11.3 mcpbridge                     QLocalServer bridge hosted by MainWindow so external gps-mcp processes drive the live front document
│   │   └── 4.11.4 mcpclientinstaller            single-owner detection and safe JSON/TOML registration for external AI MCP clients
│   └── 4.12 sessions
│       └── 4.12.1 documentsession               one open document's parts kept together, its Controller and its backup; DocumentSessions opens and closes them
└── 5 gui
    ├── 5.1 style
    │   ├── 5.1.1 wheelguard                     the mouse wheel never edits a value control: it scrolls the form around it
    │   ├── 5.1.2 theme                          The active desktop colour scheme and its shared widget and canvas roles
    │   └── 5.1.3 icons                          DPI-aware vector stroke icons tinted to the active Theme palette
    ├── 5.2 controls
    │   ├── 5.2.1 prompt                         the one way the application asks the user something or tells of a failure
    │   ├── 5.2.2 spinner                        the circular wait indicator (UI_RULES 3.1): a 270 degree accent arc on a faint ring, painted with QPainter, one turn per second
    │   ├── 5.2.3 tabclosebutton                 a document tab's close button, as editors draw it: "●" while the document has unsaved changes, "×" otherwise and whenever the pointer is on it, so the dot shows at a glance and the button still closes
    │   ├── 5.2.4 pipelinefiledialog             the file chooser for a pipeline (.conf): the system's own dialog for users, a widget form for screenshots and tests
    │   ├── 5.2.5 factorydelegate                one row look for every list of elements: name, long name, and small pills (NVIDIA, compatible ...)
    │   ├── 5.2.6 propertyeditor                 the input widget for one property, chosen from its kind (SPEC 7 and 8)
    │   └── 5.2.7 capsfieldeditor                one caps field in the caps page: "Auto" until the user pins a value
    ├── 5.3 canvas
    │   ├── 5.3.1 canvashost                     what a canvas item may ask the canvas it is on (docs/architecture/components.md, 6.3.1)
    │   ├── 5.3.2 templatepeek                   a quick look inside a template before it is inserted or expanded: a small canvas of its real pipeline, laid out by the same engine as the canvas (branches, several sinks, nested templates in a green frame), and its parameters
    │   ├── 5.3.3 items
    │   │   ├── 5.3.3.1 connectionpreview        the wire drawn from a pad while the user drags a new link; it retracts when dropped nowhere
    │   │   ├── 5.3.3.2 headerbutton             the small buttons in a template's title: "+" opens a collapsed box, "−" closes its frame
    │   │   ├── 5.3.3.3 paditem                  a pad circle on the edge of an element box (SPEC 8 colours)
    │   │   ├── 5.3.3.4 elementitem              an element box: name and factory on top, pads on the edges, changed properties below
    │   │   ├── 5.3.3.5 linkitem                 a link between two pads: one curve, or straight pieces at right angles (View > Link style), with a small badge when the link carries a caps choice
    │   │   └── 5.3.3.6 templateframeitem        an expanded template on the canvas: a green rounded border around its members, its name, a minimize button, and the template's pads on the border with a short connector to the pad each stands for inside
    │   ├── 5.3.4 canvasscene                    the scene drawn from the Controller's views
    │   └── 5.3.5 canvasview                     the QGraphicsView: grid background, wheel zoom, drag to pan
    ├── 5.4 frames
    │   ├── 5.4.1 panels                         the window's panels as dock widgets: Log, Validation, Live metrics, Properties and Caps under the canvas, the Explorer left of it
    │   ├── 5.4.2 drawer                         the left drawer (UI_RULES 1 and 2)
    │   └── 5.4.3 panelslot                      a panel page that shows one form at a time (the Properties tab, the Caps tab): a bold title, an optional muted subtitle and the form; with no form, a muted hint
    ├── 5.5 pages
    │   ├── 5.5.1 setuppage                      the full-canvas page shown when GStreamer is missing, too old or the helper cannot run (UI_RULES 3.5)
    │   ├── 5.5.2 capspage                       drawer page 3 (UI_RULES 2): the caps choice of one link plus the settings of its sink pad
    │   ├── 5.5.3 pickerpage                     drawer page 1 (UI_RULES 2): what can follow a free src pad, or the sources to start with
    │   ├── 5.5.4 propertypage                   drawer page 2 (UI_RULES 2): the form generated from an element's properties, the Request src pad counts and, when the element can attach to several sink pads, the choice of the sink pad
    │   ├── 5.5.5 templatepage                   the page that names a new template and chooses its parameters (TEMPLATE_PLAN D5, D11)
    │   └── 5.5.6 templateparamspage             the Properties tab of a placed template (TEMPLATE_PLAN D9): exactly its parameters, edited as if the template were one element
    ├── 5.6 panes
    │   ├── 5.6.1 logpanel                       the Log tab: helper stderr and events, monospace
    │   ├── 5.6.2 updatepanel                    the Validation tab: status of the last update, the error, the pads table, missing and refused lists
    │   ├── 5.6.3 telemetrypanel                 the Live metrics panel: one element's samples as a table and trends while the pipeline runs
    │   ├── 5.6.4 validationindicator            bottom right of the status bar (UI_RULES 3.1 and 3.2): the spinner, "Validating…", the elapsed seconds and Cancel; after 60 s the question Wait / Cancel / Request support; after a helper crash the message with Request support / Retry
    │   ├── 5.6.5 notificationoverlay            non-blocking floating toast notifications anchored at the bottom-right of MainWindow
    │   ├── 5.6.6 mcpclientbar                   reusable one-click toggle bar for registering gps-mcp with AI clients
    │   └── 5.6.7 mcpinspectorpanel              live MCP audit inspector panel with one-click AI client registration and JSON inspection
    ├── 5.7 dialogs
    │   ├── 5.7.1 aboutdialog                    the About dialog: what this build is and the GStreamer it runs with
    │   ├── 5.7.2 exportdialog                   single-step dialog for exporting a pipeline as a standalone RuntimeSDK shared library (.so)
    │   ├── 5.7.3 newprojectdialog               asks a project's name; its folder is <location>/<name>/ and its conf <name>.conf in it
    │   ├── 5.7.4 onboardingdialog               4-step first-launch interactive tour for GstPipeStudio
    │   ├── 5.7.5 commandpalette                 Ctrl+K quick command & action launcher
    │   ├── 5.7.6 pluginwizarddialog             the wizard that writes a custom plugin's specification: its name, archetype, pads, caps and properties
    │   └── 5.7.7 plugineditorwindow             the editor of a custom plugin's source: the code, its build output and diagnostics, Build and Reload
    ├── 5.8 explorer
    │   ├── 5.8.1 explorerentry                  one row of the Explorer: what it is, which section it is in, the file or component it stands for and its state
    │   ├── 5.8.2 explorersource                 a section of the Explorer
    │   ├── 5.8.3 exploreroperations             what the Explorer asks to be done with a row: open it, its menu, rename (with the reason a name is refused), delete, and any other action of its menu
    │   ├── 5.8.4 explorerlook                   how an Explorer entry looks, chosen in this one place from its kind and state: its text, icon, font, colour and tooltip, and the words of the menu actions it offers
    │   └── 5.8.5 explorer                       a view of the window, as IDEs have it: a header (its name and its buttons: New pipeline, New folder, Refresh, Collapse all), a filter and one tree of sections (ExplorerSource), each row an ExplorerEntry drawn by ExplorerLook
    ├── 5.9 chrome
    │   ├── 5.9.1 windowchrome                   the window's 48px command bar: the logo, the menus (File, Edit, View, Pipeline, Help) one click away, the Ctrl+K palette trigger, Undo/Redo, Export .so, Validate, Run, the theme switch and the window buttons
    │   └── 5.9.2 activityrail                   the 48px rail at the window's left edge: the views (Explorer, Plugins, MCP), each lit while it is open, the Add element and Add template pickers, and Preferences & Help
    ├── 5.10 document
    │   ├── 5.10.1 commandset                    every command of the window once: its action (words, keys, what it does), when it is on and, while it is off, why (its tooltip says so)
    │   ├── 5.10.2 diskchange                    why a tab's file changed on disk: another program wrote it, or the template library wrote a newer revision of the template the tab edits (another tab saved it)
    │   ├── 5.10.3 workspace                     what the file flows (FileOperations, SaveFlow, PluginStudio) may ask of the window: the open tabs and their files, opening something in a tab, a parent for their dialogs, and telling the user
    │   ├── 5.10.4 flows                         UI flows: the right drawer is exclusively for picking elements (PickerPage), while element Properties (PropertyPage) and link Caps / Pad settings (CapsPage) live in the bottom dock tabs
    │   ├── 5.10.5 document                      one open document, a tab of the window: its Controller, its canvas with the drawer, its flows and the pages it shows in the panels (Log, Validation, Live metrics, Properties, Caps) and in the status bar
    │   ├── 5.10.6 documentregistry              the files of the open tabs, watched on disk (one QFileSystemWatcher, over the files and their folders, so a file replaced by a rename is still seen)
    │   ├── 5.10.7 documenttabs                  the open documents as the window's tabs, as editors have them: the tab bar, the stack of their canvases, the list in tab order and the one in front
    │   └── 5.10.8 contextmenus                  the right-click menus of the canvas (empty space, an element, a selection, a template frame, a link) and of a tab, each assembled from the window's commands (CommandSet): the same actions, words and rules as the menu bar
    └── 5.11 window
        ├── 5.11.1 pluginstudio                  the window's custom plugin flows: create, edit, build, export and import, and placing one on the canvas
        ├── 5.11.2 fileoperations                the one service that acts on files and components for the user: open, rename, delete (to the trash), reveal in the file manager, copy the path, export, import, New folder, Open project folder and New project
        ├── 5.11.3 saveflow                      the one place that saves for the user, says why a save failed, and asks about unsaved changes
        └── 5.11.4 mainwindow                    toolbar, menus, the document tabs over the canvas, the Explorer and the panels, status bar (UI_RULES 2)
```

The root `gps` is a mainlib too (the top `CMakeLists.txt`): it links every level's mainlib and the SDKs. `sdk/element` is
a node of its own: `element` with its `port` is one component (C2), next to
`caps`, `property`, `buffer` and the media helpers. `apps/` holds the composition roots: `studio`, `cli`, `mcp`,
`gst_plugin`.

## 4. Build and test shape

- A leaf is a folder with its header and source side by side (and its `tests/`); `gps_component(<target> DEPS ...)`
  builds it, and
  `gps_node(<target> <children>)` makes a node's mainlib (`cmake/GpsComponents.cmake`). Targets are named by path:
  `gps_gui_canvas_items_linkitem`, node `gps_gui_canvas_items`, level `gps_gui`. Headers keep their names.
- `scripts/affected_tests.py` maps a change to its targets, follows every target above that uses them and runs the
  tests that run or cover one (`gps_test_covers` for script-driven tests).
- `scripts/check_architecture.py`: no cycle between components, folders or nodes at any depth (the list of cycles
  still to break, `scripts/architecture_cycles.txt`, is empty and only ever shrinks); a class's members and a header's
  declarations are defined in its own component.

## 5. Order of work

1. ~~This map~~ done.
2. ~~The tools~~ done: `affected_tests.py`, the cycle and component checks, `component_tree.py`.
3. ~~Break the cycles~~ done: C1–C7, the hidden ones and the module cycles.
4. ~~Move files into the tree~~ done for `pipeline`, `engine`, `app`, `gui`.
5. **Move the tests down** to the leaf they test, so a change runs only its own tests and those above it; today the
   GUI and app tests are still programs of their level.
6. **Split the oversized leaves**, one per change: `pipelinecompiler`, `graph`, `mainwindow`, `controller`,
   `canvasscene`, `builder`, `pluginlibrary`, `explorer`.
7. **Rewrite rules that carry exceptions**, starting with "unsaved" (`document/editsession`): compare what Save would
   write with what the file holds; the untitled-empty case then needs no special code.
