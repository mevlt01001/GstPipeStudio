# Step 11 – the element studio: making a GStreamer element without writing C++

Status: design, 2026-12-20. Nothing here is built yet. The user's request (2026-12-20, after trying 9d):
building an element should not ask for C++. Code is welcome but not required. Four views of one element are
wanted: blocks (like Scratch), a small Python-like language, the template split into named parts, and the plain
C++. Every change in any view is a change to the C++ file. The default editor checks code statically while it
is typed, as Visual Studio does; another editor may be chosen. A small model (≈0.5B) drives it through MCP.

## 1. What an element is: the pattern, and what changes

Every GStreamer element, written by hand in C, is the same skeleton with a few holes in it:

| Part | In C (by hand) | Fixed or a hole? |
|---|---|---|
| The type | `G_DEFINE_TYPE (GstMyElem, gst_my_elem, GST_TYPE_ELEMENT)`, the instance and class structs | fixed |
| Identity | `gst_element_class_set_static_metadata (klass, long name, class, description, author)` | **hole**: four words |
| Pads | `GstStaticPadTemplate`: name, direction, presence (always, sometimes, request), caps | **hole**: a table |
| Properties | `g_object_class_install_property` + `set_property`/`get_property` switch | **hole**: a table (name, type, range, default, when it may change) |
| Instance setup | `gst_pad_new_from_static_template`, `gst_pad_set_chain_function`, `gst_element_add_pad` | fixed (follows the pad table) |
| Caps negotiation | the `CAPS` event and `CAPS`/`ACCEPT_CAPS` queries | fixed for each kind; rarely a hole |
| Events | `SEGMENT`, `EOS`, `FLUSH_*`, `STREAM_START`, `TAG` forwarded in order | fixed |
| State changes | `change_state`: NULL→READY→PAUSED→PLAYING and back; open and close resources | **hole**: `start` and `stop` bodies, often empty |
| The work | `chain` (a buffer came), `create` (a source makes one), `render` (a sink takes one), `transform_frame_ip` (a video filter) | **hole**: one function body |
| Registration | `plugin_init` + `GST_PLUGIN_DEFINE` | fixed (follows identity) |

GStreamer's base classes (`GstBaseTransform`, `GstVideoFilter`, `GstPushSrc`, `GstBaseSink`, `GstAggregator`) fill
most fixed parts for one shape of element; `gps_elem` (sdk/element) does the same in C++ with its
archetypes: `SourceElement`, `SinkElement`, `TransformElement`, `VideoFilterElement`, `AudioFilterElement`, and
`Element` for any graph.

So **an element is a kind, a definition and one to three bodies**:

- the **kind**: what shape it has (source, sink, transform, video filter, audio filter, general);
- the **definition**: identity, pads, properties (today's `plugin.json`, `forge.spec`);
- the **bodies**: the work (`on frame`, `on buffer`, `produce`, `consume`), and optionally `start`, `stop`.

Everything else follows from those and must never be the author's problem.

## 2. What `deneme` shows (critique)

`~/.local/share/GstPipeStudio/gstpipestudio/plugins/deneme` is a sink→src element with ANY caps, made with the
window's New Element and built fine (`libgstdeneme.so`). Its `deneme.cpp` is 121 lines; the author's own work is
one line: the `push` inside `process`. Problems, the most important first:

1. **The wrong kind, and nothing said why.** `deneme` is a `GeneralElement`, chosen in New Element's list of
   kinds, which names the kinds but does not say what each asks of the author. For one input and one output with
   the same caps `forge.spec`'s own rule (`Resolved`) would pick `Transform`, whose body is one function. General
   hands the author the plumbing: caps, segment and EOS handling, a batch function, a sink role.
2. **Dead code in the author's file.** `processBatch` (used only with coordinated inputs, not chosen),
   `textBuffer` (`[[maybe_unused]]`), the sink-role and preroll branches (not a sink), unused includes. A
   newcomer cannot tell what matters.
3. **Events swallowed.** `STREAM_START` and `CAPS` are dropped and remade by the ports; a `TAG` goes on, but the
   upstream stream id and group id are lost. Correct enough for a pass-through, wrong for an element after a
   demuxer.
4. **Fixed and editable mixed by markers.** `// BEGIN GPS_PLUGIN_SPEC` … `END` regions are rewritten by the
   tool, everything else is the author's. A slip inside a region is lost on the next change; the file cannot
   say which lines are safe to touch.
5. **Wrong defaults.** The author is "GstPipeStudio", the class is empty (written as "Filter"), the description is
   the id, and every element's origin URL is the studio's own repository: an element the user ships says it is
   ours.
6. **A throw in class setup.** `readCaps` throws on bad caps inside `describe`, which runs in GObject's
   `class_init`; a throw there ends the process.

What is right and stays: `plugin.json` as the definition (`forge.spec`), the SDK doing the hard parts, the
build through the SDK's CMake package, the build status kept beside the files.

## 3. One source of truth, four views

The danger in "four views of one element" is that they disagree. C++ cannot be turned back into blocks in
general, so the C++ file cannot be what the others are made from. Decision (proposed):

- **The source of truth is the definition and the bodies**, kept beside the C++ file: `plugin.json` (as today)
  and `element.gps`, the bodies in the studio's language. The bodies are kept as a syntax tree; a body may hold
  C++ blocks verbatim.
- **The C++ file is always made from them**, the same text for the same input, on every change (each block
  moved, each word typed): "a change in the view is a change in the C++" holds, and the C++ is never stale.
- **Writing the whole C++ by hand is a one-way door.** The author may "take the C++" (as today): from then on
  the C++ file is the truth, the blocks and language views are closed for that element, and the parts view shows
  the file read-only around its holes. The studio says so before the door.

The four views, the lowest first:

| View | Shows | Edits | Made from |
|---|---|---|---|
| **C++** | the whole generated file, fixed parts dimmed and folded, holes lit | nothing, or everything after "take the C++" | the definition + bodies |
| **Parts** | the file as named parts: Identity, Pads, Properties, Start, Stop, Work, each with what it does and why it is fixed | the holes, in C++ | the same |
| **Script** | the bodies in the studio's language, Python-like | the bodies; `cpp:` blocks inside | the syntax tree |
| **Blocks** | the same tree as blocks (Scratch-like), and the buffer's way through the element | the bodies, by dragging | the syntax tree |

Blocks and script are two pictures of one tree: a change in one is the other's at once, losslessly. The parts
view's holes are the same bodies printed as C++ (a body written in script shows its C++ there, read-only; a
body written as C++ is a `cpp:` block).

## 4. The studio's language (working name: `gps`)

Python-like, small, typed by inference, compiled to C++ with no runtime of its own. A video filter:

```text
element brighten
  kind video filter
  input  sink: video/x-raw format=RGBA,GRAY8
  output src:  same as sink
  property amount: int = 20, 0..255, "How much brighter", changes while playing

on frame(f):
  for p in f.pixels():
    p.r = clamp(p.r + amount, 0, 255)
    p.g = clamp(p.g + amount, 0, 255)
    p.b = clamp(p.b + amount, 0, 255)
```

- **Hooks by kind**: video filter `on frame(f)`; audio filter `on samples(a)`; transform `on buffer(b)`
  returning a buffer or `drop`; source `on produce()` returning a buffer or `end`; sink `on consume(b)`; general
  `on buffer(port, b)` with `push(port, b)`; any kind `on start()`, `on stop()`, `on change(property)`.
- **Values**: numbers, text, booleans, lists; a buffer (`pts`, `duration`, `size`, `bytes`), a frame (`width`,
  `height`, `format`, `pixels()`, `pixel(x, y)`, `row(y)`), audio samples, a property by its name, metadata
  (`meta.get(T)`, DeepStream's `batch.frames`, `frame.objects`), time (`ms`, `s`).
- **Statements**: assignment, `if`/`elif`/`else`, `for … in`, `while`, `return`, functions (`def`), `log`.
- **C++ inside**: a `cpp:` block holds C++ verbatim with the same names in scope; the checker passes it to
  clang (§5).
- **What it is not**: no classes, no pointers, no threads, no allocation by hand; a body cannot touch pads,
  events or state, which are fixed.

The compiler (`forge.script`) is a lexer, a parser to a syntax tree, a checker, and a writer of C++ per hook.
Each emitted line carries `#line` back to the script, so a C++ error points at the script line.

## 5. Checking while typing

Two checkers, one list of problems, shown as the author types (as `doc.validationschedule` does for a
pipeline):

1. **The language's own** (instant, in-process): unknown names, wrong types (`p.r = "x"`), a value out of a
   property's range, writing to a frame mapped for reading, a source's `produce` with a way out that returns
   nothing, unreachable lines, unused variables, a property changed while playing that may not be, a pixel
   format the body does not handle (`f.format` checks).
2. **clang's** (on the generated C++, through `clangd` when it is installed, else one `clang++ -fsyntax-only`
   after a pause): for `cpp:` blocks and for "take the C++". Diagnostics map back through `#line`.

A diagnostic has a place, a severity, a sentence for someone new to GStreamer, and a fix when one is sure
("did you mean `amount`?"). The same list comes from `gps-element check <id>` (JSON), so the window, the CLI
and MCP all see one truth.

**The editor**: the studio's own by default (a code editor with highlighting, completion from the checker's
names, problems underlined). `$VISUAL` or a chosen program may be used instead; the studio watches the files
and checks what is saved.

## 6. Blocks and the buffer's way

Blocks are the syntax tree drawn: a hook is a hat block ("when a frame comes"), statements are stack blocks,
values are round slots, conditions hexagonal (Scratch's shapes, the studio's own colours). Families by colour:
Buffer, Frame, Audio, Properties, Metadata, Math, Control, Variables, Functions, C++ (a block holding code).

Beside the blocks, **the buffer's way**: the element as a box, its pads on the sides, the hook's path from
input to output drawn as steps (`frame comes in → for every pixel → change r, g, b → goes out`); a step lights
when its block is chosen. While a pipeline runs with the element in it, the counts of `doc.trend` (rate,
processing time) are written on the path.

## 7. Modules (Parnas: one secret each)

| Module | Secret | Uses | Level (est.) |
|---|---|---|---|
| `forge.spec` (exists) | the definition: `plugin.json`'s keys and rules | json | L1 |
| `forge.parts` (new) | which parts an element's C++ has for its kind, which are holes, what each does | forge.spec | L2 |
| `forge.script` (new) | the language: grammar, syntax tree, names and types in scope per hook, the checks | forge.spec | L2 |
| `forge.codegen` (exists, changes) | the C++ text: fixed parts per kind, holes filled from the tree, `#line` | forge.spec, forge.parts, forge.script | L3 |
| `forge.blocks` (new) | the blocks: families, shapes, slots; tree ⇄ blocks | forge.script | L3 |
| `forge.analysis` (new) | clang's checks on the C++, mapped back to the script | forge.codegen, os.toolchain | L4 |
| `forge.workshop` (exists) | building, the store | + forge.analysis | L5 |
| `ui.elementstudio` (new, Qt) | the four views, the buffer's way, the editor widget | the above | UI |

The command line comes first, as for every capability (K2): `gps-element parts <id>`, `gps-element check
<id>`, `gps-element script <id> [--set <file>]`, `gps-element blocks <id>` (JSON), `gps-element take-cpp <id>`.
MCP's tools (`ai.tools`) call the same: `element_parts`, `element_set_body`, `element_check`. The grammar is small
enough to give a small model as a constrained grammar (GBNF), and every answer is checked before it is kept.

## 8. Steps

- **11a** – the template right (§2): the kind found from the pads, each kind's cost said; no dead code; events forwarded; the author's name,
  class and description asked for, no studio URL; no throw in class setup; `forge.parts` and
  `gps-element parts`.
- **11b** – the language, first part: video filter and transform hooks, properties, numbers, `if`/`for`,
  pixels; `forge.script`, its C++ in `forge.codegen`, `gps-element check`.
- **11c** – checking with clang: `forge.analysis`, `#line`, the `cpp:` block.
- **11d** – the other hooks (source, sink, audio, general, start/stop, metadata, DeepStream).
- **11e** – blocks as data: `forge.blocks`, `gps-element blocks`.
- **11f** – the window: `ui.elementstudio` (designed first as an artifact, as step 9 was).
- **11g** – MCP tools and a try with a small model.

A learning page goes with 11a: an element taken apart, each part of `deneme.cpp` beside the C it replaces, for
someone who has never made one.
