# Component map

Status: updated to reflect the current module tree (`pipeline`, `gstreamer`, `studio`, `gui`, `sdk`).
Section 3 is generated from the folders: `scripts/component_tree.py` prints it, so after a change to the tree, paste
its output here.

## 1. The rules

The modularity rules (Parnas' two structures: module tree for "what is part of what" and acyclic uses DAG in CMake
`DEPS` for "who needs whom") are kept in [modules.md](modules.md) and the
[component-tree skill](../../.agents/skills/component-tree/SKILL.md).

## 2. What was found, and how it was solved

Measured on 2026-12-02 before restructuring: 312 source files, 172 components; the cycles below were resolved so the
uses graph is now acyclic at component, module, and folder-node depth:

| # | Cycle | Solved by |
|---|---|---|
| C1 | `graph` ↔ `pipeline` ↔ `templates` | containment (`groupOf`, `isInside`) and `subgraph` are the graph's own questions |
| C2 | `element` ↔ `port` (`sdk/element`) | **one component** by decision: each needs the other, an interface between them would break the SDK's ABI |
| C3 | canvas scene ↔ its items | items talk to narrow hosts (`canvashost.h`); a dropped pad asks the canvas what is under it |
| C4 | controller ↔ layout ↔ views ↔ template copies | template copies take outline and names from their owners; layout asks a `LayoutDocument` |
| C5 | save target ↔ services ↔ libraries | the library template's target lives with the library; `AppServices::targetFor` turns a session key into a target |
| C6 | main window ↔ file flows ↔ Explorer | the flows ask `Workspace` and `Notifier`; the Explorer asks `ExplorerOperations` |
| C7 | `document` ↔ `documentregistry` | `DiskChange` in a header of its own |
| hidden | `.conf` members of `Graph` in `conf.cpp`, `update()`/`run()` of `builder.h` in `session.cpp` | `conf.h` and `session.h`; the check now refuses a member or a source away from its own header |
| modules | 13 between sibling modules | moved into acyclic downward dependencies |

## 3. The tree

```
gps  (the repository root: its gates are the programs)
├── 1 pipeline
│   ├── 1.1 files                                the one way the application writes a file, and the one way it turns a name into a file name
│   ├── 1.2 launchtext                           a gst-launch command as text: recognised among other text, and cleaned into a pipeline description
│   ├── 1.3 runtime                              what a validation or a run reports: every pad with its caps, element diagnostics, run results and telemetry samples (SPEC 7)
│   ├── 1.4 capstext                             the caps text the user's choice becomes (SPEC 4.6)
│   ├── 1.5 graph                                the user's decisions as data, and every rule that edits them (SPEC 3 and 4)
│   │   └── 1.5.1 pads                           a pad and its address: what a pad is, how it is named in a graph (identity, key, the name a link holds), and how Request pads are numbered
│   ├── 1.6 names                                every name the user reads instead of an identity: an element ("filesrc 2"), a pad ("filesrc 2.video_0"), a template copy (the name of the template it is a copy of) and a parameter ("filesrc 2.location")
│   ├── 1.7 templates                            template instances inside a Graph: placing a library template, membership, parameters, the template an instance would save to the library, and the fingerprint that tells whether its content changed since the last sync
│   ├── 1.8 catalog                              what the GStreamer registry tells about element factories (SPEC 7), as plain data
│   ├── 1.9 pipeline                             one pipeline being edited: Pipeline owns the committed Graph and its revisions, GraphEditor drafts, commits, undoes and redoes, and an ExecutionPlan is what one validation or run executes
│   ├── 1.10 nodes                               what is placed on a canvas as one thing (an element or a template copy; later a plugin node) and its shape: the pads it shows to the outside, which of them are free, and whether it starts, passes on or ends a stream
│   ├── 1.11 conf                                the .conf files of a Graph (SPEC 3): reading the text, the project form with its templates/ folder, and files
│   └── 1.12 wire                                the JSON the helper programs print and the GUI reads (SPEC 7)
│       └── 1.12.1 json                          the smallest JSON writer and reader that do the job
├── 2 gstreamer
│   ├── 2.1 log                                  callback signature for engine diagnostic log lines
│   ├── 2.2 terms                                GLib text as std::string, and the two GStreamer calls that appeared in 1.20; older GStreamer (1.16 and up) gets the old equivalents
│   ├── 2.3 inspect                              what the GStreamer registry knows about elements, as the plain structs of catalog.h (SPEC 7, gps-inspect)
│   ├── 2.4 import                               a gst-launch description read into a Graph: parsed by GStreamer, then its elements, properties and linked pads (gps-import)
│   ├── 2.5 build                                builds a Graph natively into a GstBin, and the two things done with it: update() (SPEC 5: temporary ends, read every caps) and run() (SPEC 6: the real thing)
│   │   └── 2.5.1 element                        one GStreamer element as the builder needs it: made from its Element, a property written from text after checking it against the property's spec, a Request pad asked by template name, its factory's traits
│   └── 2.6 telemetry                            live samples from a running pipeline's pads (processing time, drop rate, age, queue level), never changing a buffer or the graph
├── 3 studio
│   ├── 3.1 apppaths                             the per-user folder layout passed down from the process owner: state, plugins, templates, backups, and MCP audit directory
│   ├── 3.2 buildinfo                            what this build is: its version, revision and channel, and the window title and settings name they make
│   ├── 3.3 notice                               a message for the user: its severity, title and detail, and whether the log holds more
│   ├── 3.4 contract                             the Pipeline contract types as the GUI names them, and the conversions between std and Qt text
│   ├── 3.5 supportreport                        "Request support" (UI_RULES 3.3): builds a prefilled GitHub issue and opens it in the browser
│   ├── 3.6 layout
│   │   ├── 3.6.1 graph                          what a layout engine is asked and what it answers
│   │   ├── 3.6.2 elk                            layout::Engine on ELK Layered (Eclipse Layout Kernel, elkjs) running inside QuickJS. ELK places boxes in columns with as few crossings as it can find, keeps ports where the boxes draw their pads, lays out every frame with the same rules, and routes links around boxes as curves or right-angle lines
│   │   └── 3.6.3 runner                         runs a layout::Engine on its own thread, so the window never waits for a layout
│   ├── 3.7 settings                             what the application remembers between starts, kept in memory and persisted via a callback supplied by the process owner
│   ├── 3.8 savetarget                           what a document is saved to
│   │   └── 3.8.1 saveresult                     what a write answers, whoever made it: written or not, where, and why not in the user's words
│   ├── 3.9 componentcatalog                       placeable canvas components as the picker, Explorer, Controller discover them
│   ├── 3.10 componentdocuments                    editable document targets for component libraries opened as canvas tabs
│   ├── 3.11 componentlibrary                      library management operations on reusable components for Explorer file flows
│   ├── 3.12 pluginspec                            a custom plugin's specification: its archetype, pads, caps, input, coordination and properties
│   ├── 3.13 pluginstore                           custom element plugins as agent tools manage them, answered by the studio's plugin library
│   ├── 3.14 pluginpaths                           where the custom plugins and their built libraries live, and the GStreamer search path that includes them
│   ├── 3.15 pipelineexport                        protocol for exporting an authored pipeline graph into a distributable artifact
│   ├── 3.16 elementcatalog                        what is known of the GStreamer factories, as a document and what shows it ask: the factory list, each factory's information, pad templates and traits, the questions that fetch what is not known yet, and the factories that can follow some caps
│   ├── 3.17 canvasmetrics                         the size of an element box
│   ├── 3.18 boxplacement                          pixel collision avoidance for newly placed elements and inserted queues
│   ├── 3.19 helperclient                          one asynchronous call of a helper program (gps-inspect, gps-update, gps-run, gps-monitor)
│   ├── 3.20 documenttiming                        the timings one document's validation uses (delays and timeouts); the studio reads them from the environment
│   ├── 3.21 backupstore                           where the hot-exit backups of the open documents are kept, as one document's backup asks it: write one, drop one, find one
│   ├── 3.22 templatestore                         saved templates as canvas template copies read or update them, answered by the studio's template library
│   ├── 3.23 mcptool                               an AI agent's tool (MCP) and what it works with: the document a request is for, as a protocol, and the process's catalog, plugins and exporter, as protocols
│   ├── 3.24 projects
│   │   ├── 3.24.1 projectfile                     a project is a folder: its confs, and one <folder name>.gpsproj that knows all of them and the templates they use with the revision each holds (TEMPLATE_PLAN D23, D25, like a .sln)
│   │   └── 3.24.2 versionhistory                earlier versions of a file, kept next to it in a hidden folder (TEMPLATE_PLAN D20, D25): before a save overwrites a file, the file as it was goes to <folder>/.gpsstudio/history/<file name>/<time>.conf
│   ├── 3.25 diagnosticlog                         structured application-wide diagnostic log bus segmented by channel
│   ├── 3.26 viewpreferences                       how every canvas of the process looks and moves: the link style, automatic alignment (both remembered) and moving connected elements together (this session only)
│   ├── 3.27 catalog                               what this installation's GStreamer offers, asked from gps-inspect once and kept for the session: the factory list, each factory's full information on first use, and the factories that can follow some caps
│   ├── 3.28 projecttarget                         a project's conf as a save target: what a document saved into a project writes
│   ├── 3.29 backups                               hot exit: the unsaved content of the open tabs, kept in AppPaths::backups() so that quitting asks nothing and a crash loses about a second of work
│   ├── 3.30 environment                           the GStreamer check of the process (StartupCheck): run when the window opens and again on Retry, never per tab
│   │   └── 3.30.1 startup                       the first-run check (UI_RULES 3.5)
│   ├── 3.31 templates                             the user's saved multi-element presets ("templates"): one .conf per template in the template directory
│   ├── 3.32 plugins                               the custom plugins as a component provider: create, build, edit, import and export them, and their build state
│   │   ├── 3.32.1 scaffold                      a custom plugin's sources made from its specification: the C++ file, its CMake, the AI prompt, and updates of the regions the specification owns
│   │   └── 3.32.2 toolchain                     building a custom plugin and loading it: the compiler run, its diagnostics and the result
│   ├── 3.33 export                                a pipeline exported as a standalone shared library (.so) on the runtime SDK: its name rules, generated sources and build
│   │   ├── 3.33.1 cescape                       text written into generated C++ as a string literal
│   │   ├── 3.33.2 boundaryports                 the pads an exported module offers its host, found in the flattened graph
│   │   ├── 3.33.3 modulename                    the name an exported module goes by: what makes a valid one, and a valid one made from a title
│   │   ├── 3.33.4 source                        the C++ source of an exported module, one translation unit put together in order: the graph as tables (moduletables), the code that builds them into a bin (modulebin) and its two personalities (moduleabi, moduleplugin)
│   │   │   ├── 3.33.4.1 tables                  the pipeline of an exported module as C tables: its elements, links, parameters and ports
│   │   │   ├── 3.33.4.2 bin                     the generated code every exported module shares: it builds the tables into a GstBin, links its dynamic pads and reads and writes its parameters
│   │   │   ├── 3.33.4.3 abi                     the first personality of an exported module: the runtime_sdk C99 ABI (gps_pipeline_get_module_v1) around the bin
│   │   │   └── 3.33.4.4 plugin                  the second personality of an exported module: a native GStreamer plugin whose element is the bin
│   │   ├── 3.33.5 docs                          what ships beside an exported module: an example host program and the integration guide
│   │   └── 3.33.6 build                         the build tree of an exported module: its files, its CMake, the runtime SDK it uses, and running the build
│   ├── 3.34 documents                             one open document's parts kept together, its Controller and its backup; DocumentSessions opens and closes them
│   │   ├── 3.34.1 document                      one document: its plan (gps::Pipeline), what it is saved to (SaveTarget), and the sessions that work on it
│   │   │   ├── 3.34.1.1 elementview             what the canvas shows of one element, worked out by the Controller (SPEC 8)
│   │   │   ├── 3.34.1.2 elementedit             what a properties page hands to the Controller
│   │   │   ├── 3.34.1.3 outline                 what the canvas draws as one box, worked out once for a plan and the set of expanded template copies: an element on its own, or a collapsed copy holding all its members; and the frames of the expanded copies around them
│   │   │   ├── 3.34.1.4 editnote                what one user edit of a document says about itself: its words for the support report, the element it concerned and whether it only moved or grouped boxes
│   │   │   ├── 3.34.1.5 actions                 named edits (IAction) the GraphEditor executes as one undo step: move elements, disconnect, insert a fragment
│   │   │   ├── 3.34.1.6 edit                    the one way a document changes
│   │   │   ├── 3.34.1.7 canvaslayout            nice alignment: one rule that places every box on the canvas
│   │   │   ├── 3.34.1.8 templatecopies          the template copies on one document's canvas, like modules a file imports from the library: which are expanded, which are being edited (their changes go to the library as the template's next revision), which differ from their template (the window asks what that means, once) and which the library has newer revisions of (offered once per revision)
│   │   │   ├── 3.34.1.9 views                   what the canvas and the drawer show of one document, read from its plan, its last validation and the catalog: the boxes (an element, a collapsed template copy), the frames of expanded copies, the links, the places a free src pad can go
│   │   │   ├── 3.34.1.10 validation             the validation of one document by gps-update
│   │   │   │   ├── 3.34.1.10.1 execute          validation and runs in a helper process (gps-update, gps-run): a plugin that crashes takes the helper down, not the window
│   │   │   │   └── 3.34.1.10.2 slowwatch        decides when a validation is "slow": the first question comes after 2 s, every Wait adds 15 s
│   │   │   ├── 3.34.1.11 run                    the pipeline of one document running: by gps-run, or with live metrics by gps-monitor
│   │   │   └── 3.34.1.12 import                 a gst-launch description read into a .conf file by gps-import, in the background: the file, or why not, and the warnings it gave
│   │   └── 3.34.2 backup                        the hot-exit backup of one document
│   └── 3.35 agents                              QLocalServer bridge hosted by MainWindow so external gps-mcp processes drive the live front document
│       ├── 3.35.1 registry                      insertion-ordered collection of polymorphic extensions indexed by identifier
│       ├── 3.35.2 mcphelpers                    Shared inline JSON/serialization helpers for IMcpTool implementations
│       ├── 3.35.3 audit                         process-safe persistent audit log for every MCP request and response, with live file watching
│       ├── 3.35.4 tools                         Registers built-in IMcpTool implementations into an ExtensionRegistry
│       │   ├── 3.35.4.1 catalog                 MCP tools for element discovery and studio manual
│       │   ├── 3.35.4.2 pipeline                MCP tools for reading, editing, validating, and probing pipelines
│       │   ├── 3.35.4.3 plugins                 MCP tools for listing, scaffolding, editing, and building custom element_sdk plugins
│       │   └── 3.35.4.4 export                  MCP tools for exporting compiled pipeline .so modules and host integration prompts
│       └── 3.35.5 clients                       single-owner detection and safe JSON/TOML registration for external AI MCP clients
└── 4 gui
    ├── 4.1 base
    │   ├── 4.1.1 theme                          the active desktop colour scheme and its shared widget and canvas roles
    │   │   └── 4.1.1.1 wheelguard               the mouse wheel never edits a value control: it scrolls the form around it
    │   ├── 4.1.2 brand                          application brand artwork with self-initializing embedded resources
    │   ├── 4.1.3 icons                          DPI-aware vector stroke icons tinted to the active Theme palette
    │   ├── 4.1.4 prompt                         the one way the application asks the user something or tells of a failure
    │   ├── 4.1.5 diskchange                     why a tab's file changed on disk: another program wrote it, or the template library wrote a newer revision of the template the tab edits (another tab saved it)
    │   └── 4.1.6 docks                          the window's panels as dock widgets: Log, Validation, Live metrics, Properties and Caps under the canvas, the Explorer left of it
    ├── 4.2 chrome
    │   ├── 4.2.1 commandbar                     the window's 48px command bar: the logo, the menus (File, Edit, View, Pipeline, Help) one click away, the Ctrl+K palette trigger, Undo/Redo, Export .so, Validate, Run, the theme switch and the window buttons
    │   ├── 4.2.2 activityrail                   the 48px rail at the window's left edge: the views (Explorer, Plugins), each lit while it is open, the Add element and Add template pickers, and Preferences & Help
    │   └── 4.2.3 palette                        Ctrl+K quick command & action launcher
    ├── 4.3 tabclose                             a document tab's close button, as editors draw it: "●" while the document has unsaved changes, "×" otherwise and whenever the pointer is on it, so the dot shows at a glance and the button still closes
    ├── 4.4 dialogs
    │   ├── 4.4.1 about                          the About dialog: what this build is and the GStreamer it runs with
    │   ├── 4.4.2 export                         single-step dialog for exporting a pipeline as a standalone RuntimeSDK shared library (.so)
    │   ├── 4.4.3 newproject                     asks a project's name; its folder is <location>/<name>/ and its conf <name>.conf in it
    │   ├── 4.4.4 onboarding                     4-step first-launch interactive tour for GstPipeStudio
    │   ├── 4.4.5 pluginwizard                   the wizard that writes a custom plugin's specification: its name, archetype, pads, caps and properties
    │   ├── 4.4.6 plugineditor                   the editor of a custom plugin's source: the code, its build output and diagnostics, Build and Reload
    │   └── 4.4.7 filedialog                     the file chooser for a pipeline (.conf): the system's own dialog for users, a widget form for screenshots and tests
    ├── 4.5 notifications                        non-blocking floating toast notifications anchored at the bottom-right of MainWindow
    ├── 4.6 explorer                             a view of the window, as IDEs have it: a header (its name and its buttons: New pipeline, New folder, Refresh, Collapse all), a filter and one tree of sections (ExplorerSource), each row an ExplorerEntry drawn by ExplorerLook
    │   ├── 4.6.1 base
    │   │   ├── 4.6.1.1 entry                    one row of the Explorer: what it is, which section it is in, the file or component it stands for and its state
    │   │   ├── 4.6.1.2 source                   a section of the Explorer
    │   │   ├── 4.6.1.3 operations               what the Explorer asks to be done with a row: open it, its menu, rename (with the reason a name is refused), delete, and any other action of its menu
    │   │   └── 4.6.1.4 look                     how an Explorer entry looks, chosen in this one place from its kind and state: its text, icon, font, colour and tooltip, and the words of the menu actions it offers
    │   └── 4.6.2 rename                         a row of the Explorer renamed in place (F2): every keystroke checked, the reason a name is refused shown, and Enter refused until the name can be; the rename itself runs once the editor has closed
    └── 4.7 document                             one open document, a tab of the window: its Controller, its canvas with the drawer, its flows and the pages it shows in the panels (Log, Validation, Live metrics, Properties, Caps) and in the status bar
        ├── 4.7.1 base
        │   └── 4.7.1.1 peek                     a quick look inside a template before it is inserted or expanded: a small canvas of its real pipeline, laid out by the same engine as the canvas (branches, several sinks, nested templates in a green frame), and its parameters
        ├── 4.7.2 canvas                         the scene drawn from the Controller's views
        │   ├── 4.7.2.1 base
        │   │   ├── 4.7.2.1.1 host               what a canvas item may ask the canvas it is on (docs/architecture/components.md, 6.3.1)
        │   │   ├── 4.7.2.1.2 pad                a pad circle on the edge of an element box (SPEC 8 colours)
        │   │   ├── 4.7.2.1.3 header             the small buttons in a template's title: "+" opens a collapsed box, "−" closes its frame
        │   │   └── 4.7.2.1.4 element            an element box: name and factory on top, pads on the edges, changed properties below
        │   ├── 4.7.2.2 link                     a link between two pads: one curve, or straight pieces at right angles (View > Link style), with a small badge when the link carries a caps choice
        │   │   └── 4.7.2.2.1 capslabel          how caps are written on a link: "mediatype=video/x-raw · width=640 · …". The link draws it, the layout measures it to leave room for it
        │   ├── 4.7.2.3 frame                    an expanded template on the canvas: a green rounded border around its members, its name, a minimize button, and the template's pads on the border with a short connector to the pad each stands for inside
        │   ├── 4.7.2.4 preview                  the wire drawn from a pad while the user drags a new link; it retracts when dropped nowhere
        │   ├── 4.7.2.5 dragchain                what the other boxes do while one is dragged
        │   └── 4.7.2.6 view                     the QGraphicsView: grid background, wheel zoom, drag to pan
        ├── 4.7.3 drawer                         the editing flows of one document: what to pick in the right drawer (an element, a component), and the Properties and Caps tabs of an element, a link or a template copy, each ending in one edit of the Controller
        │   ├── 4.7.3.1 base
        │   │   ├── 4.7.3.1.1 frame              the left drawer (UI_RULES 1 and 2)
        │   │   └── 4.7.3.1.2 propertyeditor     the input widget for one property, chosen from its kind (SPEC 7 and 8)
        │   ├── 4.7.3.2 picker                   drawer page 1 (UI_RULES 2): what can follow a free src pad, or the sources to start with
        │   │   └── 4.7.3.2.1 factoryrow         one row look for every list of elements: name, long name, and small pills (NVIDIA, compatible ...)
        │   ├── 4.7.3.3 properties               drawer page 2 (UI_RULES 2): the form generated from an element's properties, the Request src pad counts and, when the element can attach to several sink pads, the choice of the sink pad
        │   ├── 4.7.3.4 caps                     drawer page 3 (UI_RULES 2): the caps choice of one link plus the settings of its sink pad
        │   │   └── 4.7.3.4.1 capsfield          one caps field in the caps page: "Auto" until the user pins a value
        │   ├── 4.7.3.5 newtemplate              the page that names a new template and chooses its parameters (TEMPLATE_PLAN D5, D11)
        │   ├── 4.7.3.6 templateparams           the Properties tab of a placed template (TEMPLATE_PLAN D9): exactly its parameters, edited as if the template were one element
        │   └── 4.7.3.7 slot                     a panel page that shows one form at a time (the Properties tab, the Caps tab): a bold title, an optional muted subtitle and the form; with no form, a muted hint
        ├── 4.7.4 panes
        │   ├── 4.7.4.1 log                      the Log tab: helper stderr and events, monospace
        │   ├── 4.7.4.2 validation               the Validation tab: status of the last update, the error, the pads table, missing and refused lists
        │   ├── 4.7.4.3 metrics                  the Live metrics panel: one element's samples as a table and trends while the pipeline runs
        │   └── 4.7.4.4 statusbar                bottom right of the status bar (UI_RULES 3.1 and 3.2): the spinner, "Validating…", the elapsed seconds and Cancel; after 60 s the question Wait / Cancel / Request support; after a helper crash the message with Request support / Retry
        │       └── 4.7.4.4.1 spinner            the circular wait indicator (UI_RULES 3.1): a 270 degree accent arc on a faint ring, painted with QPainter, one turn per second
        └── 4.7.5 setup                          the full-canvas page shown when GStreamer is missing, too old or the helper cannot run (UI_RULES 3.5)
```

The root `gps` is an umbrella target (the top `CMakeLists.txt`): it links the top-level subsystem targets and the SDKs.
`sdk/element` (`element` + `port`, `caps`, `property`, `buffer`, and media helpers) and `sdk/runtime` are standalone
SDKs.

## 4. Build and test shape

- A module is a folder with its header and source side by side (and its `tests/`); `gps_component(<target> DEPS ...)`
  builds it, `gps_component(... PARTS ...)` attaches child submodules whose targets remain linkable by additional
  users, `gps_family(... MEMBERS ...)` builds a polymorphic base and its derived variants, and `gps_node(<target> <children>)`
  groups child targets (`cmake/GpsComponents.cmake`). Targets are named by path: `gps_gui_document_canvas_link`,
  `gps_studio_export`, `gps_pipeline_graph`. Headers keep their names.
- `scripts/affected_tests.py` maps a change to its targets, follows every target above that uses them, and runs the
  tests that run or cover one (`gps_test_covers` for script-driven tests).
- `scripts/check_architecture.py` enforces zero cycles (components, modules, folder nodes), no folder-ancestor uses,
  member-homes, header job lines, Protocol Class shape, Qt-free engine modules, and stateless shared modules.
  Use `--levels` to inspect the computed uses DAG levels.
