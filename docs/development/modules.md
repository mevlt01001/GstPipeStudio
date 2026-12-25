# Module guide

Written by `scripts/module_guide.py` from the headers; do not edit it by hand.

One module is one folder of `src/`, one CMake target and one job. What a module hides is the decision that may
change without touching another module. A module uses only modules of a lower level; level 0 uses none.
`scripts/check_uses.py --levels` prints who uses whom.

## Plain values

What the other modules speak in: a document, a plan, caps, pads. No GStreamer, no Qt.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`model.caps`](../../src/model/caps) | 0 | A caps structure as plain values: what a pad can carry, readable without GStreamer. | How a caps structure is shown to the other modules. |
| [`model.capswords`](../../src/model/capswords) | 0 | Says fixed caps in a person's words. | Which of the many fields matter at a glance (the size, the format, the rate, whose memory), and how each is written. |
| [`model.catalog`](../../src/model/catalog) | 1 | What the registry tells about element factories, as plain values. | How factory information is shown to the other modules (entries, pad templates, properties, the registry's summary). |
| [`model.everyday`](../../src/model/everyday) | 2 | The elements one meets every day, by what one wants to do. | Which they are, their groups and the order of both (a pipeline's, from its beginning to its end), what each does in a few plain words, and what else one would type to find it. |
| [`model.factoryfilter`](../../src/model/factoryfilter) | 3 | Which factories a typed text and three choices leave. | What makes a factory a source, a filter or a sink, which of its pads a choice asks for, which domain it is of (its class's words; DeepStream: NVIDIA's own), what a typed text looks through (its name, the plain words model.everyday has for it, its long name, its class), and the words a command line and a menu use for each choice. |
| [`model.graph`](../../src/model/graph) | 1 | A pipeline document as it is held in memory. | The representation of the document: what a .conf file carries (positions are not kept). |
| [`model.history`](../../src/model/history) | 2 | The undo history of a document. | A step is the whole document as it was (documents are small: a copy is cheap and never wrong), and how many steps are kept. |
| [`model.kind`](../../src/model/kind) | 2 | What kind of thing an element is, at a glance. | How it is known: from its pads and the words of its class, and by name for the few whose class says nothing of it. |
| [`model.meter`](../../src/model/meter) | 0 | The raw counts of what flowed through one plan element between two readings. | Their representation. gst.pipeline counts them; engine.metrics makes numbers people read of them. |
| [`model.mismatch`](../../src/model/mismatch) | 1 | Why two formats do not meet, and which element makes them. | Which fields of a format decide, how each is said in a few words, and what turns one into the other. |
| [`model.padkey`](../../src/model/padkey) | 0 | The name of a pad inside a plan. | The naming scheme. |
| [`model.plan`](../../src/model/plan) | 1 | What the engine runs: elements, links and run-time parameters, as plain values. | The representation of the engine's input and its structural rules. |
| [`model.stock`](../../src/model/stock) | 4 | What there is to add to a pipeline, as a list in groups. | Which groups there are and their order (the user's own first, then the everyday ones, then all from A to Z), what is told of each thing, and that a search looks through all of them at once. |

## GStreamer

The only modules that include its headers. Everything above them sees plain values.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`gst.base`](../../src/gst/base) | 0 | How the program talks to the GStreamer and GLib C API, for gst.* modules only. Starts GStreamer in this process and shows it plugins; no GStreamer header, so the programs can call it. Where engine text lines go: one function, no GStreamer header. | Version differences (1.20 and later), reference and GError ownership. |
| [`gst.mismatch`](../../src/gst/mismatch) | 3 | Finds the link at which a pipeline's formats did not meet. | How it is traced. |
| [`gst.parse`](../../src/gst/parse) | 4 | A pipeline description (gst-launch) as a plan. | How GStreamer's parser builds a description, and how what it built is read back. gst_init must have been called. |
| [`gst.pipeline`](../../src/gst/pipeline) | 4 | A live GStreamer pipeline built from a Plan; no GStreamer header, so engine code stays GStreamer-free. | Building elements, Request and Sometimes pads, linking them as they appear (pad-added), caps filters, state changes, bus messages and whom they belong to, EOS, teardown, the pad probes that count what flows. |
| [`gst.pretend`](../../src/gst/pretend) | 0 | An element that acts as a detector, to try others on. | What it says is in the picture, where, and how that is written on a buffer: GStreamer's regions of interest, with a "detection" of a confidence and an object_id. |
| [`gst.registry`](../../src/gst/registry) | 3 | What the GStreamer registry of this process knows about element factories; no GStreamer header. | The registry questions: listing, looking again, a factory's role (source, sink, filter), pad templates and their pad properties, properties, which factories accept caps, loading a plugin file, the version and counts, which elements are not here. |
| [`gst.standin`](../../src/gst/standin) | 1 | Keeps a pipeline that is only looked at from writing a file or sending anything. | Which elements write or send, and what is left of one meanwhile. |
| [`gst.unseen`](../../src/gst/unseen) | 0 | Keeps a pipeline's video sinks from opening a window on the screen. | How a sink asks for the window it draws in, and what it is given: an X window that is never shown. |
| [`gst.value`](../../src/gst/value) | 2 | Writes a property from text, but only a text that really is a value of that property; reads caps as values. | Text <-> typed value: GType names, ranges, what GStreamer would otherwise accept silently (volume=5 ignored, -5 on an unsigned turned into 4294967291, "" turned into 0). |

## Engine

Checks, plays, measures and imports pipelines, in this process or in child processes.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`engine.api`](../../src/engine/api) | 2 | What every engine offers, wherever it runs (in this process or in a child process). | – |
| [`engine.explain`](../../src/engine/explain) | 4 | What sets a running pipeline's pace, in a plain sentence. | Which measured numbers mean which trouble, how sure they must be before anything is said, and what helps against it. |
| [`engine.local`](../../src/engine/local) | 6 | The engine in this process: answers the registry's questions, validates, runs and imports pipelines. | The run and validation loops: threads, how often they look at the bus, how many log lines they hold. gst_init must have been called. engine.supervisor puts this same engine in a child process. |
| [`engine.metrics`](../../src/engine/metrics) | 3 | What a run's samples say, and how often they come. | The definition of every measured number. |
| [`engine.policy`](../../src/engine/policy) | 3 | How long things may take, when a validation has seen enough, and what a run that met a problem ends as. | The numbers and the verdicts. |
| [`engine.silence`](../../src/engine/silence) | 5 | Names what a check, or a run, waits for in vain. | How it is found from what came through each pad, what to ask about each kind of source that says nothing, when a run in which something says nothing is asked about it, and what a pipeline without a source is good for. |
| [`engine.supervisor`](../../src/engine/supervisor) | 6 | The engine in child processes: what the engine does, where a crash or a hang cannot reach the caller. | Worker process lifetimes, the isolated registry of a plugin file, framing, the SIGTERM -> SIGKILL escalation. |
| [`engine.verdict`](../../src/engine/verdict) | 5 | What a live pipeline's state means as a run's result. | Which of the things gst.pipeline reports ends a run, as what, and in which words. |

## Document

A pipeline document: read, written, edited, laid out, kept and remembered.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`doc.answer`](../../src/doc/answer) | 5 | Tells a person at a terminal what a command found out. | The signs, the words and the columns: what is said first, what is left out because it says nothing, and which of the measured numbers fit beside each other. |
| [`doc.arrangement`](../../src/doc/arrangement) | 3 | Where the user put the boxes, while the document is open. | How long a place given by hand is kept. |
| [`doc.backups`](../../src/doc/backups) | 1 | Hot exit's backups: the documents not saved, kept in a folder, so that quitting asks nothing and a crash loses little. | The folder's files. |
| [`doc.conffile`](../../src/doc/conffile) | 2 | Turns .conf text into a Graph and a Graph into .conf text. | The text syntax. |
| [`doc.diagram`](../../src/doc/diagram) | 2 | What of a document is drawn, and where. | Which boxes a document has (its elements, then its template references), the pad rows of each (a pad only a link names is drawn too), which lines join them, and the size of a box no one measured. |
| [`doc.editops`](../../src/doc/editops) | 6 | The document's edits as JSON calls: each operation's name and arguments, and a list of them run on a document. | The operations (add_element, connect, set_property, …), the fields each takes and what they mean, the names a call gives new elements (an `id`), and what a run of them answers (the elements made, the warnings). |
| [`doc.editrules`](../../src/doc/editrules) | 4 | Edits a document. | What an edit may do and what it takes along: which pad a link goes to, what goes when an element goes. |
| [`doc.environment`](../../src/doc/environment) | 3 | What the studio needs from a computer, and what of it is not there. | What is asked (GStreamer's start and its version), the oldest GStreamer the studio runs on, and what most people need besides: one element stands for each of Ubuntu's usual packages. |
| [`doc.examples`](../../src/doc/examples) | 1 | The pipelines that come with the studio, in their own words. | Where in its file an example says what it does and how that is read: the comment before the pipeline, its title, a line of nothing, its words, a line of nothing, "parameter: what it is". |
| [`doc.hotexit`](../../src/doc/hotexit) | 6 | One document's part in hot exit: when its unsaved work is written to the backups, and when its backup goes. | The wait after a change; that work not saved is written and a document that is what its file holds has no backup; that the backup it was reopened from is the one it goes on writing. |
| [`doc.importing`](../../src/doc/importing) | 2 | An imported pipeline as a new document. | What a document makes of it: a caps filter element becomes the caps of a link, the header. |
| [`doc.known`](../../src/doc/known) | 1 | Which pipeline files may be started here without asking. | That it goes by a file's path, not by what is in it (a file one works on changes all day), how the paths are kept, and how many. |
| [`doc.launchsyntax`](../../src/doc/launchsyntax) | 2 | A pipeline in the gst-launch language. | Its grammar (words, quotes, escapes, links, caps filters, names, brackets), how a value is written so that a shell and GStreamer read it back, and which pads a link means that names none. |
| [`doc.launchtext`](../../src/doc/launchtext) | 0 | A gst-launch command as a person pastes it: recognised, and cleaned into a pipeline description. | What surrounds the description (continued lines, VAR=value, the command's name and flags, what follows a \| or >), and what a shell and gst-launch-1.0 make of its quotes and backslashes before GStreamer's parser sees them. |
| [`doc.library`](../../src/doc/library) | 3 | The factory catalog, asked once. | What is kept (every answer of the catalog but a plugin file's) and when it is forgotten (Refresh). |
| [`doc.lookup`](../../src/doc/lookup) | 2 | The boxes of a document that fit what is typed. | What of a box is looked through: its name, its factory or its template, and every value that was set in it. |
| [`doc.mending`](../../src/doc/mending) | 7 | Puts into a document what its links lack. | How it is known that an element put in has helped, and that what was put into a link in vain goes again. |
| [`doc.pace`](../../src/doc/pace) | 4 | How each box of a running pipeline keeps up. | What is told of a box that several elements are drawn in (the one that works longest), and which share of the time between two pictures an element needs. |
| [`doc.panechoice`](../../src/doc/panechoice) | 0 | Which pane below the work is open. | What opens and closes by itself (what was asked for shows its answer), and that it gives way again to what the user had chosen. |
| [`doc.picture`](../../src/doc/picture) | 3 | A pipeline drawn as an SVG text. | What a picture shows of a pipeline (the window's boxes, without what is there to be pressed and with the properties that were set), how text stays in its box without a font to measure it by, and how light and dark go into one text. |
| [`doc.planning`](../../src/doc/planning) | 4 | The Plan to run, taken out of a document. | Which part of a document runs. |
| [`doc.privacy`](../../src/doc/privacy) | 2 | Takes out of a pipeline what is its owner's alone. | What is private (who one is in an address, a stream's key, what is a secret by its name in a property, an address, a header or JSON, where one keeps one's files) and what stands in its place. |
| [`doc.problems`](../../src/doc/problems) | 6 | What is wrong with a pipeline, each thing once. | Which parts of a report tell of the same thing (a refused link, the pads it starves and the time that ran out waiting for it are one problem), what is only unfinished, which is told first, and the words for each. |
| [`doc.projectfile`](../../src/doc/projectfile) | 4 | A project: a folder of pipelines and the one file that knows them and the templates each uses. | A project's layout (<folder>/<folder name>.gpsproj, its main <folder name>.conf, its templates/), the .gpsproj's format (an INI: [project] name and format, one [conf <file>] each, template names in hex with the revision used), and the per-user list of projects (one path a line; a project no longer on the disk drops out), which tells what a template's change reaches. |
| [`doc.remedy`](../../src/doc/remedy) | 5 | The one edit that gets rid of a trouble, for a button. | Which edit a check's diagnostic or a run's explanation stands for, how it is said in a few words, and when the document has no place for it. |
| [`doc.session`](../../src/doc/session) | 5 | One document at work: opened, changed, undone, validated, saved. | A document's life – the file it is in, whether it was changed since, whether what validation last said is still about it, and what the file says of it (complete; the number new names continue from). |
| [`doc.sharelink`](../../src/doc/sharelink) | 3 | A pipeline as a web address, and back. | The address, and how a pipeline's .conf text is packed into the part behind its "#", which a browser sends to nobody. |
| [`doc.standing`](../../src/doc/standing) | 7 | How what is in front is just then, in a word and in a sentence. | Which of several things that are so is told, and the words. |
| [`doc.support`](../../src/doc/support) | 3 | A problem report the user sends as a GitHub issue. | What a report holds and in what order, how the user's and the host's name are kept out of it, how long a line may be, and how a report fits in an issue's link (the oldest log lines go first). |
| [`doc.templates`](../../src/doc/templates) | 3 | The templates: found, kept, and the references to them in a document opened. | What a reference is and how it is placed (new element names, parameter values, the links and exposes that name "<copy>" and "<member>.<pad>"), the caps-field parameter forms, where template files are and what a library is. |
| [`doc.timeline`](../../src/doc/timeline) | 3 | The earlier versions of a document, each with what was done next. | How two documents are compared (box by box, by name; then what joins them) and in which words the difference is told, short enough for a row of a list. |
| [`doc.trend`](../../src/doc/trend) | 3 | A run's samples, kept for the window to show. | What is kept of a run (the last kKept samples of each element), how a rate is made of counts, what each number is called and what it means, and how a measured number is written and scaled. |
| [`doc.validationschedule`](../../src/doc/validationschedule) | 1 | When a document is validated again. | The wait after an edit, longer when a validation takes long, that an edit cancels the validation that runs, and that one of a document from somewhere else waits until it is asked for. |
| [`doc.versions`](../../src/doc/versions) | 1 | The earlier versions of a file, kept beside it: what a save went over. | Where they are kept (<folder>/.gpsstudio/history/<file name>/<when>-<n>.conf), how a version is named (the UTC time it was replaced, which sorts), how many are kept (the newest kKept), and that nothing is kept when the file is not there yet or holds what replaces it. |
| [`doc.view`](../../src/doc/view) | 6 | What a document shows of itself: each box's pads, what a selected box or link shows, the factories it needs, and a reference's file. | Which of the catalog's answers a box shows (an element's pad templates, a reference's open pads); what a selection shows (an element's factory and values, a reference's template, parameters and values, a link's caps and its sink pad's properties); which factories a document asks the catalog for (those of the templates it refers to too); which file a reference's box opens. |

## Custom elements

From a definition, blocks or a script to C++, and from C++ to an installed element.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`forge.blocks`](../../src/forge/blocks) | 6 | A script shown as Scratch-like blocks, and blocks written back as the script. | Which block each part of a script is (its kind, family, shape and words, the slots it holds) and the blocks' JSON, both ways. |
| [`forge.codegen`](../../src/forge/codegen) | 4 | The C++ and CMake text of a custom element, made from its definition. | The text: how gps_elem (sdk/element) is used by each kind of element, what each frozen part (forge.parts) holds, and where the author begins in each hole. |
| [`forge.draft`](../../src/forge/draft) | 8 | What was written in an element and is not in its file yet. | When a text may go into the file, which other programs write too: only while the hole it is for still has the text this author last saw there. |
| [`forge.parts`](../../src/forge/parts) | 3 | A custom element's C++ file as named parts: the frozen ones the studio writes, the holes the author writes. | How a part is marked in the file (a line of its own, "// gps:frozen <name>", "// gps:hole <name>", "// gps:end <name>"), which parts each kind of element has and in which order, which are holes, and what each does, said for someone who has never made an element. |
| [`forge.script`](../../src/forge/script) | 5 | The studio's element language: a Python-like text for a hole of an element's C++, checked and turned into that C++. | The language: its grammar, the names and types in scope in each kind's hook, the checks and their words, the C++ each line becomes, and how a script is kept in its hole above that C++. |
| [`forge.spec`](../../src/forge/spec) | 2 | A custom element's definition: what plugin.json says, what kinds of element there are, and when it is right. | Plugin.json's keys, options and defaults; every rule a definition must follow, the kinds of element and what each asks of its ports. |
| [`forge.store`](../../src/forge/store) | 3 | The custom elements on the disk: one folder each. | The folders' layout, plugin.json's place and the keys it has besides the definition's, what makes a folder an element, how a half-written one is never seen; how a build is remembered, so that only a module that was verified, from the sources as they are, is installed; what makes GStreamer notice a new module. |
| [`forge.trial`](../../src/forge/trial) | 6 | A custom element tried on a moving test picture. | The pipelines an element is tried and shown in (the test picture, what stands around the element so that its formats and size do not matter), how the pictures before and after it are kept, and when two pictures count as different. |
| [`forge.way`](../../src/forge/way) | 6 | A buffer's way through a custom element, told step by step. | How each kind's way is told: what the locked parts do before and after the work, and the words each line of the script becomes, for someone who has never made an element. |
| [`forge.workshop`](../../src/forge/workshop) | 7 | Custom elements from a definition to an installed module: the steps and their order. | – |

## Export

A pipeline made into a library that other programs load.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`ship.manifest`](../../src/ship/manifest) | 2 | What a packaged pipeline says about itself: its name, its parameters, its open ports. | The text it is embedded as. ship.package writes it into the module it builds; ship.module, inside that module, reads it back. |
| [`ship.module`](../../src/ship/module) | 6 | A packaged pipeline: one shared library that is both a C module and a GStreamer plugin. | How the runtime's C calls (sdk/runtime's abi.h) drive a live pipeline: threads, locks, what a stop and a new start are; and how the same pipeline is an element. |
| [`ship.package`](../../src/ship/package) | 6 | A pipeline made into a package: a shared library that other programs load. | What is checked before, what is compiled, what the package's folder holds. |

## AI clients

The MCP server, and its place in the open window.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`ai.audit`](../../src/ai/audit) | 2 | The record of what AI clients asked and what they were told. | The file (mcp_audit.jsonl, a JSON object a line), its keys, how several programs write it at once, and how its end is read when it is large. |
| [`ai.bridge`](../../src/ai/bridge) | 2 | The document in front of the studio's window, for another program. | How the two meet: a socket in the user's folder that only the user's own programs may use, what is sent over it, and how long an answer is waited for. |
| [`ai.clients`](../../src/ai/clients) | 2 | The studio's MCP server registered with the AI clients of this machine. | Which clients there are, how each is noticed, where it keeps its servers and in what form, what else it gets (the skills). |
| [`ai.handoff`](../../src/ai/handoff) | 1 | A question about the open pipeline, put into an AI app. | The question's words, how much of a trouble goes into it, which app can be opened with a question, and the address that does it. |
| [`ai.tools`](../../src/ai/tools) | 8 | What an AI client can ask the studio, and the answers. | The Model Context Protocol and everything offered through it: the tools and what they take, the resources, the prompts, the manual. |
| [`ai.transport`](../../src/ai/transport) | 2 | Carries requests from an AI client and the answers back: MCP's stdio transport. | How a message is framed (one JSON-RPC 2.0 object a line), the two threads that keep a long request from making the client wait for anything else, cancelling, and what is still answered when the client goes away. |

## Window

Qt Widgets. The window calls the modules above and holds none of their rules.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`qtui`](../../src/qtui) | 1 | Work done off the GUI thread, its end told back on it. An element or a template on its way from a list to a canvas. Tells when a file changed on the disk. A window without the desktop's title bar: moved by its own bar, resized by its edges. The studio's icons, drawn as lines in the scheme's colours. Whether things on the screen may move. What the desktop says of the user's settings. The questions the studio asks a person. A list's rows: an icon, what it is, and under it a word on it. How large everything in the program's windows is drawn. A line to search in, with room for a button at its end. Panes whose borders are dragged: lit while held, and where two borders meet, both move at once. The small shapes Qt draws by itself, drawn as the studio's icons. The studio's colours and fonts, put on the whole application. Text in a window, as the studio writes it. | The threads, and how a result crosses back to the thread that asked (Qt's queued calls). How Qt is made to tell it: editors and the studio replace a file instead of writing into it, after which Qt watches nothing, so its folder is watched too; what comes in a burst is told once, when it is over. How near an edge the mouse must be, and how the desktop is asked to move or resize (QWindow's startSystemMove and startSystemResize, so it snaps and tiles as a framed window does). Their drawings, as path data (SVG's), and how one becomes a button's icon: sharp at every scale, in the colour of its button's state, other when the scheme is another. Where the desktop keeps the user's wish that they do not (Settings > Accessibility), and how it is asked without waiting for it. That it is asked over the desktop's portal (D-Bus), how its answers are wrapped, and that nobody waits for a desktop that has none. How a question is put (Qt's dialogs). How such a row looks (bold over muted, the icon on its square, NVIDIA's mark, lit under the mouse), and the head of a group of them, which opens and closes. The sizes there are to choose from, and how Qt is told of another while windows are open: as if they had come to a screen with finer dots. How it looks and is cleared (its ×, or Esc). How a border looks, hears the mouse and finds the other border at a meeting point (Qt's QSplitterHandle, asked where the mouse is). Which of Qt's primitives those are (arrows, ticks, boxes to tick, the box of a choice) and how big they are. Which of the two schemes the system wants, and how Qt is told (the Fusion style, one palette and one style sheet). How a heading and a paragraph look and wrap, and that a person's own text is never read as HTML. |
| [`ui.activity`](../../src/ui/activity) | 3 | What AI clients did on this computer, listed, the newest first. | How something done is shown (in the client's words, its time as people say it, who did it), and how the list keeps up while it is seen. |
| [`ui.aiguest`](../../src/ui/aiguest) | 15 | Lets AI clients work on the document in front. | What they may do to it and when: nothing while it runs, while the user answers a question, or on a state they have not seen; each change is one step the user can undo, and is told. |
| [`ui.askflow`](../../src/ui/askflow) | 3 | The way from a pipeline in trouble to an AI app that sees it. | What has to be in place before one can be asked (the app, its connection, leave to work in the window), what the user is asked on the way, and what is done where no app takes a question. |
| [`ui.beginpage`](../../src/ui/beginpage) | 2 | What an empty pipeline says: how one begins. | Its words, and the ways it offers. |
| [`ui.blocksview`](../../src/ui/blocksview) | 7 | A script's blocks, read and changed by hand. | How blocks look, are hit and are dragged, and how a slot is written in. |
| [`ui.boxart`](../../src/ui/boxart) | 9 | How a box of a pipeline looks. | Its measures (as wide as its words, in steps, so that boxes below one another often have one width), what is written where, and how it says that it is chosen, how fast it works, that it is the slowest or has a problem. |
| [`ui.canvas`](../../src/ui/canvas) | 11 | The view of a document's pipeline, and the hands on it. | What the mouse and the keys do on it (choose, move, link, drop, pan, zoom), which part of the drawing is seen when it, the view or what lies over the view changes, and how often a flowing link is drawn. |
| [`ui.chart`](../../src/ui/chart) | 4 | One number of a run over time, a line for each element. | How it is drawn (the newest at the right, a gap where nothing is known, round numbers beside it) and what is told of the time under the mouse. |
| [`ui.codeview`](../../src/ui/codeview) | 2 | An editor for a script or C++. | How code is written and read on the screen: its colours, the line numbers, the lit lines, a problem under its words, the words offered while typing, and the indent Enter and Tab keep. |
| [`ui.definitionform`](../../src/ui/definitionform) | 3 | A custom element's definition, filled in by hand. | Which of a definition's fields a person fills in, in which words. |
| [`ui.disknotice`](../../src/ui/disknotice) | 6 | The strip over a document that says its file was changed by another program, and asks what to do. | When the file is looked at (it changed, the document can take a change again), and in which words what doc::Session::CheckDisk found is told: a strip while there is something to choose, else a word in passing. |
| [`ui.dock`](../../src/ui/dock) | 9 | The work, and below it a strip of one line that opens panes. | How the strip tells (a name with its count, one sentence, a guest), what gives way when it is narrow, and that the panes have one height in every tab, kept while the program runs. |
| [`ui.document`](../../src/ui/document) | 14 | One open document of the window: a tab. | What a tab holds (the document, its canvas, and below them its problems, numbers and log), and how its flows are wired to it: ui.editflow changes it, ui.fileflow asks and writes its file, ui.runflow checks and runs it, ui.exportflow packages it; doc.view says what is shown. |
| [`ui.drawing`](../../src/ui/drawing) | 10 | A pipeline, drawn: its boxes, the links between them, the words beside the links; and what of it is where. | Which piece of it is drawn by what, and what is drawn again when something changes: a box only when it looks other than before, a link that flows only along its line. |
| [`ui.editflow`](../../src/ui/editflow) | 12 | What the user does to a pipeline, as edits of the document. | What a key, a drop, a property changed or something copied becomes; that an element new to the catalog is asked for first, off the GUI thread, and edits still come in the order they were made; and that a box moved is undone among the document's own steps. |
| [`ui.elementflow`](../../src/ui/elementflow) | 10 | Custom elements made, built and installed from the window. | What is asked (the kind a new element starts as, which one to build), that a new one opens in the desktop's editor and is built, installed and tried at once, how forge.workshop runs off the GUI thread and is stopped, and where what it says is shown: the compiler's lines in a Log, the outcome there and in the status bar, a failure as an error. |
| [`ui.elementlist`](../../src/ui/elementlist) | 9 | What there is to add to a pipeline, to choose from. | How it is listed (groups that open and close, a row each), and how the search and the role, pads and domain choices are shown. |
| [`ui.elementstudio`](../../src/ui/elementstudio) | 10 | A custom element made by hand, in a tab. | How the four views of one C++ file, its blocks, its script, its parts and itself, follow each other. |
| [`ui.explorer`](../../src/ui/explorer) | 5 | The project panel: a folder's pipelines, or the projects to open. | How a project is shown and gone through (its pipelines, then its template copies; with none open, the projects known), which project is shown (the one of the document in front, until another is chosen), and when the folder is read again. |
| [`ui.exportflow`](../../src/ui/exportflow) | 10 | The open document made into a shared library, from the window. | What is asked before (qtui::Prompt::AskPackage), how ship.package runs off the GUI thread and is stopped, and where what it says is shown: the compiler's lines in the log, the outcome there and in the strip, a failure as an error. |
| [`ui.fileflow`](../../src/ui/fileflow) | 6 | The file commands, and the question before a document is left. | Which question comes before New, Open, Import and closing (Save / Don't Save / Cancel); that Save goes to Save As when the document is in no file; what Import asks, how long it plays to find late pads, and that it opens a new document; the words of a failure. |
| [`ui.findbar`](../../src/ui/findbar) | 12 | Finds boxes of the pipeline by what is typed. | How what fits is shown (it is lit, the rest fades) and gone through (Enter the next, Shift+Enter the one before, Esc the end). |
| [`ui.finder`](../../src/ui/finder) | 15 | Finds a command, an element or a template, and does it. | Where they come from (GStreamer's elements, the templates beside the pipeline in front, the user's own elements), that they are read off the GUI thread, and what is asked where: the list on the left, the palette over the window, or only what fits behind a pad. |
| [`ui.help`](../../src/ui/help) | 4 | What the Help menu opens. | The web pages' addresses, and how each answer is shown: a window of its own over the main one. |
| [`ui.history`](../../src/ui/history) | 4 | A document's earlier versions, listed, to go back to one. | How a version is shown (its time as people say it, and what the save after it did), and how one is chosen. |
| [`ui.inspector`](../../src/ui/inspector) | 9 | What is selected, with its properties to look at and change. | How it is headed, searched and listed, and that a row that is being worked on stays where it is while the document answers. |
| [`ui.installrow`](../../src/ui/installrow) | 2 | The command that brings what is missing, and a button that copies it. | How it is shown and that it only copies: the studio installs nothing. |
| [`ui.linkart`](../../src/ui/linkart) | 2 | How a link of a pipeline looks. | Its line, the dashes that go along it while something passes, how near it is touched, and where its words stand (above its longest level piece). |
| [`ui.look`](../../src/ui/look) | 8 | Which icon and which colour stand for what the rules name. | The sign of each kind of element and of each tone; the same in the lists, on the canvas, in the bars and in the inspector. |
| [`ui.menus`](../../src/ui/menus) | 2 | The window's menus. | What is in which menu and in which order (a table), and how a command becomes an action: its words, its keys, whether it is on, why not. |
| [`ui.palette`](../../src/ui/palette) | 9 | What one types to find a command or an element, and run it. | How the best of many is found and shown while one types (search's rules), and which keys choose. |
| [`ui.panes`](../../src/ui/panes) | 9 | What a run does, in numbers, while it plays and after. What a run says, line by line, and how it ended. What is wrong, to read, to go to and to put right. | How they are laid out: how it goes and why on top, then a row for each element and a column for each number; the column chosen is drawn over time beside them, the row chosen is the line picked out. How a run's end is worded. How a problem looks, and that a press on it leads to where it is. |
| [`ui.runflow`](../../src/ui/runflow) | 12 | The document checked and run, off the GUI thread, and shown. | That an edit is checked after doc.validationschedule's pause and ends the check that runs; how a check and a run go off the GUI thread and their answers come back; where they are shown (the problems, the log, the numbers, the canvas). |
| [`ui.settings`](../../src/ui/settings) | 3 | The window where the user makes the choices the studio keeps. | What there is to choose, and how an AI client that has the studio, another studio or none is shown and changed. |
| [`ui.shareflow`](../../src/ui/shareflow) | 7 | The open document given to others, from the window. | What of it goes into a picture's file or onto the clipboard, and what the user is told: what was left out because it is private. |
| [`ui.sidebar`](../../src/ui/sidebar) | 2 | The rail and the panel it shows: one at a time, or none. | How the panels take turns (a click on another's button shows it, a click on the shown one's hides it), and that what is no panel, as the settings, stands at the rail's foot. |
| [`ui.stage`](../../src/ui/stage) | 13 | The canvas, and what floats over it. | Where each of them is (the inspector at the right, the zoom under it, what is looked for on top, how to begin in the middle), when the inspector comes and goes, and that the canvas knows what it hides. |
| [`ui.tabs`](../../src/ui/tabs) | 2 | What is open, a tab each. | How a tab is closed and how one is added (the + stands behind the last of them), and how one that is not saved looks. |
| [`ui.templateflow`](../../src/ui/templateflow) | 4 | What can be done with a kept template, from its menu. | Which questions each needs, and how the answer is told. |
| [`ui.topbar`](../../src/ui/topbar) | 9 | The bar over the window: the menus, the search, how the pipeline is, Check, Run and Stop, and the window's own buttons. | How its buttons follow their commands, that Stop stands where Run does while something plays, and what the bar leaves out when the window is narrow. |
| [`ui.trialview`](../../src/ui/trialview) | 7 | The picture before and after a custom element, moving. | How the two are shown side by side in step, and what is said beside them. |
| [`ui.window`](../../src/ui/window) | 16 | The main window: what is open, a tab each, and what is around it. | How the parts are put together (the bar on top, the panel on the left, the tabs), which command is on (commands' rules from the window's and the front tab's state), which tab a file opens in, and when a tab or the window may close. |
| [`ui.zoombar`](../../src/ui/zoombar) | 12 | How large the pipeline is seen, told and changed with a press. | Its four buttons: smaller, life size, larger, all of it. |

## Computer

Files, folders, processes, the clock and the command line.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`os.cli`](../../src/os/cli) | 0 | A command-line tool's process plumbing: its answer on the real stdout, its help, its version, and its stop signals. | File descriptors, signals, terminals, what a shell takes for one word, where the program is, what it was called and which version it is. |
| [`os.clock`](../../src/os/clock) | 0 | How long it is since a moment. | Which clock measures it (monotonic: a changed wall clock does not move it), how its unit is spelled, and how a length of time is told. |
| [`os.files`](../../src/os/files) | 0 | Reading and writing files whole, the names and paths files are found by, and temporary folders. | How files are read, written, named and held for a while. |
| [`os.lock`](../../src/os/lock) | 0 | A file that one running program at a time has for itself. | How the system keeps it, and that it lets go of it when the program ends, however that happens. |
| [`os.machine`](../../src/os/machine) | 1 | What the computer is: its system, its processor, its NVIDIA driver, who uses it. | Where each is read (/etc/os-release, uname, the driver's /proc file, the password database, the host name). |
| [`os.packages`](../../src/os/packages) | 0 | How to get a GStreamer element that is not installed. | Which of Ubuntu's packages brings it, what needs a graphics card or comes from somewhere else, what NVIDIA's images leave out, when a name is only a slip of the pen, and the words for each. |
| [`os.places`](../../src/os/places) | 1 | Where the programs' own files and the user's are. | The folders' names, the environment variables that move them, and what stands when none is set. |
| [`os.process`](../../src/os/process) | 0 | One child process: found, started, waited for, ended. | Fork and execve, the child's environment and file descriptors, how a program that cannot start says so, reaping. |
| [`os.toolchain`](../../src/os/toolchain) | 2 | Building a CMake project. | Which programs do it and with which arguments, how their output is read, how a build is stopped. |

## Shared

Small modules that belong to no group.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`calls`](../../src/calls) | 2 | The arguments a JSON call takes: what each is, the check of a call, and reading them. | The kinds of argument and which JSON values each takes (a text is also a number, true or false), what a call that is not right is told, and that null is as if the argument were not given unless it says something. |
| [`colors`](../../src/colors) | 0 | The studio's colours by role. | The values of the two schemes, dark and light. |
| [`commands`](../../src/commands) | 0 | The studio's commands: names, keys, and why one is off. | The set of commands and the rules that turn them off. |
| [`cppliteral`](../../src/cppliteral) | 0 | A text as it is written in C++ code. | How any byte is written inside a C++ string literal. |
| [`geometry`](../../src/geometry) | 1 | Where a box goes among those that are already placed. | The free place a new box gets when the others may not move: beside what it is linked to, below what is in the way. |
| [`identifier`](../../src/identifier) | 0 | The name a thing gets from the words a person typed. | How words become lowercase letters, digits and underscores. |
| [`json`](../../src/json) | 1 | Writes and reads JSON text; no dependency, the output is always valid UTF-8. | JSON syntax and escaping. |
| [`layoutengine`](../../src/layoutengine) | 0 | Where each box of a graph is drawn. | The layout algorithm (layers from left to right, broken into rows where they get too wide, sorted until few links cross, and moved until the links lie straight). |
| [`nvidia.badge`](../../src/nvidia/badge) | 0 | Whether a factory gets the NVIDIA badge in listings. | The rule, a name prefix. |
| [`routing`](../../src/routing) | 0 | Which way a link runs between placed boxes. | The shapes a way may have (right angles, at most four corners) and what makes one better than another: short, few corners, round the boxes, and apart from the links that are there already, but for those of the same pad. |
| [`search`](../../src/search) | 0 | How well a thing fits the words that are typed. | What counts more: the name's beginning, the name, the plain words said of it, its description; and that what one meets every day comes before what fits as well. |
| [`sight`](../../src/sight) | 1 | Which part of a drawing a view shows, and how large. | How small a drawing may be shown before only its beginning is, the room round it, and that a view moves no further than it must. |
| [`utf8`](../../src/utf8) | 0 | The letters of a text. | Which bytes are one letter in UTF-8, and which are none. |
| [`wire`](../../src/wire) | 5 | The engine's answers as JSON lines, the form other programs read, and the engine worker's protocol. | Which keys and values a message has. |

## Programs

They read arguments and wire the modules; they hold no rule.

| Module | Level | Job | Hides |
|---|--:|---|---|
| [`gps-check`](../../src/programs/gps-check) | 7 | Checks a .conf: its elements, links and formats. | – |
| [`gps-doctor`](../../src/programs/gps-doctor) | 7 | Whether the studio can run here, and a problem report to send. | – |
| [`gps-edit`](../../src/programs/gps-edit) | 8 | A pipeline document made, changed and shown from the command line, with the same edit operations as the MCP's edit_pipeline. | – |
| [`gps-element`](../../src/programs/gps-element) | 8 | Makes and changes custom GStreamer elements. | – |
| [`gps-engine-worker`](../../src/programs/gps-engine-worker) | 7 | The engine in a child process of engine.supervisor. | – |
| [`gps-import`](../../src/programs/gps-import) | 7 | Writes a gst-launch description, or the pipeline in a link, as a .conf. | – |
| [`gps-inspect`](../../src/programs/gps-inspect) | 7 | What the installed elements are and what fits them. | – |
| [`gps-mcp`](../../src/programs/gps-mcp) | 9 | The studio for an AI client, over the Model Context Protocol. | – |
| [`gps-monitor`](../../src/programs/gps-monitor) | 7 | Runs a .conf and tells what flows through it. | – |
| [`gps-project`](../../src/programs/gps-project) | 6 | Projects, folders of pipelines, from the command line. | – |
| [`gps-run`](../../src/programs/gps-run) | 7 | Runs a .conf for real. | – |
| [`gps-ship`](../../src/programs/gps-ship) | 7 | Makes a .conf into a shared library for other programs. | – |
| [`gstgpsconf`](../../src/programs/gstgpsconf) | 5 | Libgstgpsconf.so: every *.conf in GPS_PIPELINE_PATH is a GStreamer element named after its file. | – |
| [`gstpipestudio`](../../src/programs/gstpipestudio) | 17 | The studio's window, one pipeline at work. | – |
