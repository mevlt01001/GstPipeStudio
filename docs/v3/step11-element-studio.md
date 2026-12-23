# Step 11 – the element studio: making a GStreamer element without writing C++

Status: design, 2026-12-20; §3 decided by the user the same day; 11a–11e and 11g built; 11f (the window) is next. The user's request (2026-12-20, after trying 9d):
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

Decided by the user (2026-12-20): **the base is always the C++ file.** The three upper views are made from it and
write into it; each change in any of them is a meaningful change in that file. There is no "take the C++" door.

- **The C++ file is divided into marked parts**, every line in one, each a line of its own:
  `// gps:frozen <name>` or `// gps:hole <name>`, then `// gps:end <name>` (`forge.parts`). The parts and their
  order are the same for every kind: `head`, `includes`, `class`, `identity`, `pads`, `properties`, `setup`,
  `machinery`, `work.begin`, `work`, `work.end`, `helpers`, `values`, `register`.
- **Frozen parts are the pattern (the boilerplate).** They are written from the kind and the definition
  (`plugin.json`) and can never be changed by the author: a whole file whose frozen parts differ is refused
  (`Workshop::SetSource`), `gps-element check` names them, `gps-element restore` (and every change of the
  definition) writes them again. A view shows them dimmed and read-only.
- **Holes are the author's**: `includes`, `work` (what happens to each buffer), `helpers` (members and functions
  kept between buffers). They are kept, word for word, through every change of the definition.
- **`plugin.json` is the definition**, written with the file; the frozen parts follow from it.
- A file made before step 11a (`// BEGIN GPS_PLUGIN_SPEC` regions) still works: only its regions change.

The four views, the lowest first:

| View | Shows | Edits |
|---|---|---|
| **C++** | the whole file, frozen parts dimmed and locked, holes lit | the holes, in C++ |
| **Parts** | the file as named parts, each with what it does and why it is frozen ("the microscope") | the holes, in C++ |
| **Script** | a hole in the studio's language, Python-like, made to write C++ more easily | the hole; `cpp:` blocks inside |
| **Blocks** | the same as blocks (Scratch-like), and the buffer's way through the element; code blocks hold C++ or script | the hole, by dragging |

Script and blocks are two pictures of one syntax tree. The tree is kept inside its hole, in a structured comment
above the C++ made from it, so the C++ file alone holds everything: open it, and the script and blocks come back
from it; build it, and the comment is only a comment. A hole written in C++ by hand is a `cpp:` block to the
upper views.

## 4. The studio's language (`forge.script`, C62)

Python-like, small, typed by inference, written as C++ with no runtime of its own. It writes a hole: the script
is kept inside the hole as `//|` lines, above the C++ made from it, so the base C++ file holds everything
(§3). The definition (pads, properties, identity) stays in `plugin.json`; the script is the work.

Built in 11b: the video filter's and the transform's work.

```text
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
        if p.x < 2:
            p.g = 200
```

- **Hooks**, one per kind:
  - video filter `on frame(f)`: `f.width`, `f.height`, `f.format`, `for p in f.pixels():` (`p.r`… 0–255, `p.x`, `p.y`);
  - transform `on buffer(b)`: `b.size`, `b.pts`, `b.duration`; it goes on at the end, `drop` drops it;
  - audio filter `on samples(a)` (11d): `a.channels`, `a.rate`, `a.count`, `for s in a.samples():` with
    `s.value` (−1…1, kept in range), `s.channel`, `s.index`; S16LE and F32LE, interleaved; other formats go
    on unchanged, with a warning;
  - sink `on buffer(b)` (11d): the buffer ends there; `drop` is an error, `return` ends early;
  - source `on buffer(b)` (11d): `b` is a new buffer of zeros, its time set (33 ms each), `b.index` counts the
    buffers before it; `stop` ends the stream (`GST_FLOW_EOS`).
  - Not yet: a general element (several pads: write it in C++), `on start()`, `on stop()`, the bytes of a
    buffer and a source's pixels (a `cpp:` block can).
- **Values**: whole numbers (`int64_t`), numbers (`double`), `True`/`False`, texts; the frame (`width`,
  `height`, `format`, `pixels()`), the pixel of a `for p in f.pixels():` (`x`, `y`, and the channels `r`, `g`,
  `b`, `a`, `gray`: a value given to a channel is kept within 0..255), the buffer (`size`, `pts`, `duration`;
  times in nanoseconds, -1: none; `pts` and `duration` can be set), each property by its name (read only).
- **Kept from one buffer to the next** (15a): `count = 0` at the left edge, above the hook. It begins as a number, a
  text or `True`/`False`, is changed in the hook as any name (no `global`), and lives as long as the element; each
  element in a pipeline has its own. In the C++ it is a `struct GpsKept` in the work, held by the one member the
  `helpers` hole gets (`std::any gps_kept_;`), so what is kept can change without the class changing.
- **Functions of one's own** (15a): `def half(x):` at the left edge, called from the hook or from another. In the C++
  a lambda in the work. What each value is given as, and what comes back, is worked out from its calls: a whole
  number and one with a point become one with a point, other mixtures are an error. A pixel, a sample, the frame or the
  buffer can be given. It knows what it is given, what is kept and the properties. Errors: it calls itself, `drop` or
  `stop` in it (the hook's to decide), a value given back only sometimes. One that is never called is warned about.
- **Lists** (15d): `seen = []`, `last = [0, 0]`, kept at the left edge or not. One list holds one kind of value: numbers,
  texts or `True`/`False`; which, is worked out from what is put in it. `append`, `pop(0)`, `pop()`, `clear()`, `[place]`
  (from 0; -1 is the last) read and set, `len`, `sum`, `min`, `max`, `in`, `not in`, `for one in seen:`. A function is
  given the list itself, not a copy. A place that is not there reads as nothing and is said once on the terminal; a list
  stops at a million values. Not: a list of lists, `b = a`, `==`, giving a list back. `sdk/element` `gps_elem/lists.h`.
- **One pixel by its place** (15d, a video filter): `f.pixel(x, y).r` is read and set, `f.original(x, y).r` is the frame as
  it came, copied once a frame and only when a script reads it. Outside the frame the nearest pixel is read and nothing is
  set. In a loop that changes pixels, reading `pixel` is warned about: it may be changed already.
- **Statements**: assignment (`=`, `+=`, `-=`, `*=`, `/=`), `if`/`elif`/`else`, `for … in range(…)` and
  `for p in f.pixels()`, `while`, `break`, `continue`, `pass`, `return`, `drop`, `print(…)` (to the
  terminal), `log(…)` (GStreamer's log, `GST_DEBUG=default:4`).
- **Functions**: `clamp`, `min`, `max`, `abs`, `int`, `float`, `round`, `sqrt`. `/` gives a number with a
  point; `//` and `%` count as Python does.
- **Pixel formats**: `pixels()` reads RGBA, BGRA, ARGB, ABGR, RGBx, BGRx, xRGB, xBGR, RGB, BGR and GRAY8;
  frames in another format go on unchanged; the checker says so, and the element does, once, when it gets one.
- **C++ inside**: a `cpp:` block holds C++ lines as they are, with the script's names in scope (the frame is
  `f`, a pixel is a `uint8_t*`); 11c checks it with clang.
- **What it is not**: no classes, no pointers, no threads; it cannot touch pads, events or state, which are
  frozen.

The compiler is a lexer, a parser to a syntax tree, and a translator that checks the tree and writes the C++
of each line. The headers the C++ needs (`<algorithm>` for `clamp`) are added to the `includes` hole, never
taken away. A change of the definition writes the script's C++ again; when the script no longer fits (a
property it reads was taken away), the change is refused and nothing is written.

## 4a. What a detector found

`for o in f.objects():` goes through what a detector before the element found: `o.label`, `o.confidence` (0 to 1, -1 not
said), `o.id` (after a tracker, else -1), `o.left`, `o.top`, `o.width`, `o.height` in the frame's own pixels, `o.source`
(its camera, in a batch). `f.found` is how many. In a video filter `for p in o.pixels():` goes through that object's
pixels, cut at the frame's edge. A transform and a sink have `b.objects()` and `b.found`; they see no pixels, so they
read NVIDIA memory's buffers too. A source and sound have none.

**Where it is read** (`sdk/element`, `gps_elem/objects.h`): one header, two writers it knows. GStreamer's own regions of
interest, always; DeepStream's batch metadata when its headers were there when the element was compiled. Nothing of
DeepStream is linked: the same element loads on a machine without it. DeepStream's boxes are measured in the muxer's
picture and are scaled to the frame's.

**Tried without a detector:** the test picture has nothing to find, so an element is tried behind `pretenddetector`
(`gst.pretend`), which says that two persons and a car move through any picture; the result says that they are made up.
It belongs to the studio's engine, so `gst-launch-1.0` and a shipped library do not know it. "Use it in a pipeline"
puts it before the element: there the real detector goes later.

## 5. Checking while typing

Two checkers, one list of problems, shown as the author types (as `doc.validationschedule` does for a
pipeline):

1. **The language's own** (instant, in-process): unknown names, wrong types (`p.r = "x"`), a value out of a
   property's range, writing to a frame mapped for reading, a source's `produce` with a way out that returns
   nothing, unreachable lines, unused variables, a property changed while playing that may not be, a pixel
   format the body does not handle (`f.format` checks).
2. **The compiler's** (11c): the element's own compile command (CMake's `compile_commands.json`) run with
   `-fsyntax-only` on the text being written, nothing built (`os::CheckSyntax`): for `cpp:` blocks and holes
   written in C++. Each diagnostic names the part it is in and, in a hole written from a script, the script
   line it comes from: every line of C++ the language writes knows its script line
   (`CompiledScript::lines`, `ScriptLineOf`). A build's diagnostics are placed the same way.

A diagnostic has a place, a severity, a sentence for someone new to GStreamer, and a fix when one is sure
("did you mean `amount`?"). The same lists come from the command line, `gps-element script <id>` (the
language's) and `gps-element analyze <id>` (the compiler's), so the window, the CLI and MCP all see one truth.

**The editor**: the studio's own by default (a code editor with highlighting, completion from the checker's
names, problems underlined). `$VISUAL` or a chosen program may be used instead; the studio watches the files
and checks what is saved.

## 6. Blocks and the buffer's way

Blocks are the syntax tree drawn: a hook is a hat block ("when a frame comes"), statements are stack blocks,
values are round slots, conditions hexagonal (Scratch's shapes, the studio's own colours). Families by colour:
Buffer, Frame, Audio, Properties, Metadata, Math, Control, Variables, Functions, C++ (a block holding code).

**As data** (11e): a block is a JSON object with its `block` kind (`hook`, `set`, `do`, `if`, `for`, `while`,
`pass`, `drop`, `stop`, `break`, `continue`, `return`, `cpp`, `note`; values `number`, `text`, `bool`, `name`,
`member`, `call`, `op`), its `family`, `shape` and `words`, the script `line` it stands on, an optional `note`,
and its slots (`target`, `value`, `conditions`/`bodies`, `variable`/`in`/`body`, `args` …). Only the kind and
the slots are read back; the words are for people. The palette lists, for the element's kind, every block with
its words, its script and the line it must stand under (a pixel's `p.r` under `for p in f.pixels():`), and
offers only what the input can have (no `p.gray` for RGBA).

Beside the blocks, **the buffer's way**: the element as a box, its pads on the sides, the hook's path from
input to output drawn as steps (`frame comes in → for every pixel → change r, g, b → goes out`); a step lights
when its block is chosen. While a pipeline runs with the element in it, the counts of `doc.trend` (rate,
processing time) are written on the path (not built yet, see 11f).

**As sentences** (11f): a block says its `phrase`, `set {target} to {value}`, with a JSON pointer for each slot,
so what draws blocks knows no word of the language. A change by hand is one of four edits (`forge/blocks/edit.h`:
put, take, move, change a slot), each answering the new script or why not.

**Read by someone who never coded** (15b). What a block says is a sentence with nothing in it that has to be known
first:

- **No names that say nothing.** There is one frame and one pixel at a time, so `for p in f.pixels(): p.r = 0` reads
  "for each pixel / set red to 0". Names are said only where one could be taken for another (a loop over pixels in
  another one). The script has them always; the JSON too, only the `phrase` leaves them out.
- **A block is right as it is put.** The palette's places are white fields to fill (`0 > 0`), never names nobody made
  (`a + b`, `n > 0`); a test puts every block of every kind in a new element and compiles it. A step for a repeat or a
  function says so when it is let go elsewhere. A name has its own blocks as soon as it has a value.
- **Each family begins with what it is about** (`about`), and signs are those of school: ×, ÷, ≠, ≤.
- What a function is given is written in its block ("with nothing" at first); its calls follow a change of it.

**The left edge** (15a): `hooks` holds all that stands there in its order: `keep` ("keep {name}, at first
{value}") and `function` ("define {name} with {params}"; for one that works on a pixel, its name for it is
`item`: "define {name} for a pixel, with {params}") beside the `hook`. They are put over the hook wherever
they are let go, with a name not taken yet; they are deleted, not moved; the hook stays. A name changed there
changes where it is used. The palette also has the script's own words: a block for each kept value and each
function, given `p` when it works on a pixel. A step that works on a pixel, put in a function, makes the
function be given the pixel. On the buffer's way a function's steps are told where it is called.

## 7. Modules (Parnas: one secret each)

| Module | Secret | Uses | Level (est.) |
|---|---|---|---|
| `forge.spec` (exists) | the definition: `plugin.json`'s keys and rules | json | L1 |
| `forge.parts` (11a, C61) | the parts of an element's C++: names, order, frozen or hole, what each does, the markers | forge.spec | L2 |
| `forge.script` (11b, C62) | the language: grammar, syntax tree (with its comments), names and types in scope per hook, the checks, the C++ of each line, how a script is kept in its hole; the tree written back as a script; the words of each kind's hook | forge.spec, forge.codegen | L4 |
| `forge.codegen` (exists, changes) | the C++ text: each frozen part per kind, where the author begins in each hole, a property's field name | forge.spec, forge.parts | L3 |
| `forge.blocks` (11e, C63) | the blocks: kinds, families, shapes, words, slots; tree ⇄ blocks JSON; the palette | forge.script, json | L5 |
| `forge.workshop` (exists) | building, checking, the store; places a compiler's diagnostic in its part and script line | + forge.script, forge.blocks | L6 |
| `os.toolchain` (exists, grows) | + checking one file without building it: the compile command from CMake, `-fsyntax-only` | + json | L1 |
| `forge.way` (11f, C64) | which steps a buffer takes through an element, in which words | forge.script, forge.spec | L5 |
| `forge.draft` (11h, C65) | when a typed text may go into the file that other programs write too, and what is kept till then | forge.workshop, forge.parts, forge.script | L7 |
| `forge.trial` (11i, C66) | what an element is tried on, and how the pictures before and after it are taken in step and compared | forge.spec, forge.store, engine.api, engine.policy | L7 |
| `ui.trialview` (11i, C37) | how the two pictures are shown side by side, and what is said beside them | forge.trial, qtui | UI |
| `ui.codeview` (11f, C37) | an editor for a script or C++: colours, line numbers, marks, words offered | qtui | UI |
| `ui.blocksview` (11f, C37) | how blocks look, are hit, dragged and written in; the palette | forge.blocks, json, qtui | UI |
| `ui.definitionform` (11f, C37) | which fields of a definition a person fills in, in which words | forge.spec | UI |
| `ui.elementstudio` (11f, C37) | how the four views of one C++ file follow each other | the above, forge.workshop | UI |

The command line comes first, as for every capability (K2): `gps-element parts <id>`, `gps-element check
<id>`, `gps-element set-hole <id> <hole> <file>`, `gps-element restore <id>` (11a); `gps-element script <id>`,
`gps-element set-script <id> <file>` (11b); `gps-element blocks <id>` (JSON) later.
MCP's tools (`ai.tools`) call the same: `element_parts`, `element_set_body`, `element_check`. The grammar is small
enough to give a small model as a constrained grammar (GBNF), and every answer is checked before it is kept.

## 8. Steps

- **11a** (done) – the template right (§2) and in parts (§3): no dead code (`processBatch` only when coordinated,
  `textBuffer` only when used, `<cstring>` and `barrier.h` only when needed); STREAM_START forwarded with its id
  (a stream id per output when there are several); no studio URL in the element; caps GStreamer cannot read give
  a warning, not a throw in class setup; `forge.parts`; `gps-element parts | check | set-hole | restore`; the MCP
  guide writes in holes. Checked by building and playing one element of every kind. Left for 11f: asking the
  author's name and class in the window, each kind's cost shown there (`forge::CostOf` has the words).
- **11b** (done) – the language, first part (§4): video filter and transform hooks, properties, numbers,
  `if`/`for`/`while`, pixels, `print`/`log`, `cpp:` blocks; `forge.script`; `gps-element script | set-script`;
  `check` also says when the C++ under a script was changed by hand. Checked by building and playing an element
  written in it (its pixels read back).
- **11c** (done) – checking with the compiler: `os::CheckSyntax`, the script line of every C++ line,
  `gps-element analyze`; build diagnostics carry their part and script line. No `forge.analysis` module and no
  `#line`: how to check is `os.toolchain`'s secret, which line came from where is `forge.script`'s, and the
  workshop joins them.
- **11d** (done) – the audio filter, sink and source hooks, `stop`, a starter script for each kind. Checked by
  building and playing one of each (`halve` on S16LE and F32LE read back, `zeros count=3 ! counter`). Left
  for later, when someone needs them: general elements, start/stop hooks, bytes, metadata, DeepStream.
- **11e** (done) – blocks as data: `forge.blocks` (C63); `gps-element blocks <id>` gives the work as blocks
  and the palette of its kind, `gps-element set-blocks <id> <file>` writes the work from blocks. Blocks are the
  script's tree: `forge.script` keeps comments in the tree (a comment becomes a note block and a `// …` line
  in the C++) and writes a tree back as a script (`PrintScript`), so script → blocks → script gives the same
  script. Each kind's words (`WordsOf`) are the palette, each one checked to compile.
- **11f** (done) – the window, to the design drawn as an artifact. `Elements > New Custom Element…` makes the
  element and opens its studio in a tab; `Edit Custom Element…` and the palette (Ctrl+K) open one that is there.
  - **Four views** of the one C++ file: Blocks, Script (its C++ under it), Parts (what each does), C++ (whole).
    A line chosen in one is lit in all, and in the buffer's way beside them. Frozen parts are dim and only read.
  - **One text**: the script's editor holds what the blocks and the script share, so there is one undo. 0.3 s
    after the last key a script without errors is written into the file; one with an error stays in the tab,
    which asks before it closes. The compiler looks 1.5 s after a change, in the background.
  - **Problems**: the language's and the compiler's in one list; a click goes there, a sure fix is a button.
  - **The definition** is a form beside the views; what the script needs cannot be taken away (the workshop says).
  - **C++**: "Go on in C++…" makes the work the C++ its script became; "Begin with blocks" is the way back. Each
    asks first. "Open in my editor" opens the file; what is saved there is read back into every view.
  - **Command line**: `gps-element way <id>`; the rest was there (11a–11e).
  - Checked by `elementstudio_test` (real workshop and compiler) and `gui_smoke`: an element made of a script,
    seen as blocks, built, installed and in the catalog. Left: a running pipeline's numbers on the way.
- **11h** (done) – 11f looked at critically, and what was wrong put right:
  - **A new filter did nothing.** It took any format, so its neighbours agreed on one `pixels()` cannot read, and
    the frames went on unchanged without a word. `Starter` names the formats a script can change (a test of
    `forge.script` holds it to them), and an element that still gets another says so once on the terminal.
  - **Written work was lost** when the file could not take it, when another program had changed the same hole, when
    a script waited for a property that `Edit` then added, and when the view was changed within 0.3 s of typing in
    Parts. `forge.draft` (C65) is the one owner of what is typed and not in the file yet: a text goes into the
    file only while its hole there is still the one last seen; else it is kept and the author chooses, "Keep mine"
    or "Take the file's". Nothing is built while something is held.
  - **A file could break for good.** A `// gps:` line is refused in a hole and in a script; `restore` (in the
    studio "Repair the file") finds the holes' text again when such lines were changed by hand and keeps the file
    as it was in `<id>.cpp.broken`.
  - `gui_smoke` now plays the element it made in a plain pipeline and reads its pixels; before, it only built it.
- **11i** (done) – what a newcomer got stuck on. A tester who knew nothing of the program was given a hidden screen, a
  mouse and a keyboard, and the wish "an effect that takes the red out, seen on a moving picture". It was reached in 34
  actions, but not without guessing. Put right:
  - **After "Build and install" nothing led on.** It is "Build and try" now: once installed, the element plays on a
    moving test picture (`forge.trial`, C66), and the Result tab shows before and after side by side, how much changed,
    and "Use it in a pipeline". Also `gps-element try <id> [<folder>]` and MCP's `try_custom_plugin`.
  - **Dragging from the list did nothing.** An element dropped on the canvas is added; on a link it goes in between, on
    a box behind it (`doc::Editor::AddAfter`; `gps-doc after`, operation `add_after`).
  - **An empty canvas said nothing.** It says how a pipeline begins, and a button begins one.
  - **What comes next?** A free src pad has a "+"; it asks, and offers only the elements that take what it gives.
  - **Blocks**: "do nothing" goes when a real block comes; a value let go in a body becomes "set … to 0".
  - **Words**: Short name, Dropped, Latency, "its output goes nowhere"; what a pad or a number is, on hover.
- **11g** (done) – MCP tools: `get_custom_plugin_parts`, `set_custom_plugin_hole`, `get_/set_custom_plugin_script`,
  `get_/set_custom_plugin_blocks`, `analyze_custom_plugin`. The `element-sdk` guide teaches the three ways (the
  language first) and its table of hooks is made from `forge::WordsOf`, so the guide and the language cannot
  disagree. Checked through the real `gps-mcp`: the guide's own script written, a `cpp:` mistake found by
  `analyze_custom_plugin` on its script line, the blocks sent back unchanged give the same script, built and played
  (its pixels read back). Not done: a try with a small model (it spends the user's quota; the kit in
  `~/.cache/gps-mcp-trial` can run it later).

- **15a** (done) – values kept from one buffer to the next, and functions (§4, §6). Checked by playing: an element that
  counts its frames through a function and clears the red with another, twice in one pipeline, each with its own count
  (`cli_own_test`). Left in the language: lists, one pixel reached by its place, the bytes of a buffer.
- **15b** (done) – the blocks' words and shapes gone through as someone who never coded: the user asked what `p`, `f` and
  "red of p" were. §6 says the rules. The Result tab says what its numbers are ("0 is none, 255 is full").
- **15c** (done) – what a detector found, in the script and as blocks (§4a). Checked by playing: on the host and in CI
  behind the pretend detector (`cli_own_test`), and by hand in the DeepStream container behind `nvinfer` and
  `nvtracker`, on a frame scaled after the detector. Left: changing or adding detections, and pixels in NVIDIA memory
  (`nvvideoconvert` to `video/x-raw` stands before a video filter).

- **15d** (done) – lists, and one pixel by its place, in the script and as blocks (families Lists and Places). The
  translator was split first: `kinds` (types and what each hook gives), `roles` (what a function is given), `words` (the
  palette). Checked by playing a mirror and a list (`cli_own_test`).

A learning page goes with 11a: an element taken apart, each part of `deneme.cpp` beside the C it replaces, for
someone who has never made one.
