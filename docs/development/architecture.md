# Architecture

GstPipeStudio is a window and a family of command line programs over the same modules. What the window can do, a command
line can do too: the window is only one user of the modules below it.

## Two structures

The code is cut by David Parnas' two rules, and a script checks both.

**What is part of what** is a tree of folders. A folder of `src/` is one module with one job, and it hides one decision
that is likely to change: a file format, a waiting time, the way GStreamer is called. When that decision changes, one
module changes. The first line of a module's header says its job, the sentence after `Secret:` says what it hides. The
[module guide](modules.md) is made from those lines.

**Who uses whom** is not a tree but a graph without a cycle, written in each module's `CMakeLists.txt`:

```cmake
gps_module(doc.planning SOURCES planning.cc DEPS doc.conffile doc.templates model.graph model.plan os.files)
gps_test(doc.planning planning_test tests/planning_test.cc)
```

`DEPS` is the one place that says whose headers a module may include. The compiler refuses any other include
(`scripts/lint.sh`), and `scripts/check_uses.py` refuses a cycle, a dependency nobody needs and a file in the wrong place.
A module's level is one more than the highest level it uses; `scripts/check_uses.py --levels` prints them.

Four boundaries hold everywhere:

- Only `gst.*` includes GStreamer. Everything above it sees plain values (`model.*`).
- Only `qtui`, `ui.*` and `programs/gstpipestudio` use Qt.
- Only a program reads the environment and the user's folders, and passes down what the modules need.
- What only the window can do has no place in `ui.*`: the rule goes to a module below, and a program gets a use for it.

## From a file to a picture

```mermaid
flowchart LR
  conf[".conf file"] -->|doc.conffile| graph["Graph<br/>model.graph"]
  graph -->|doc.editrules| graph
  graph -->|doc.planning| plan["Plan<br/>model.plan"]
  plan -->|wire| worker["gps-engine-worker<br/>engine.local"]
  worker -->|gst.pipeline| gst["GStreamer"]
  gst -->|caps, errors, counts| worker
  worker -->|wire| answer["report, samples, result"]
  answer --> session["doc.session"]
```

1. **A document** is a `.conf` text file: elements, their properties and the links between them. In memory it is a `Graph`.
   `doc.editrules` is the only module that changes one: it decides which pad a link goes to and what goes when an element
   goes. Every change is one undo step.
2. **A plan** is what is run. `doc.planning` takes it out of the document: templates are opened, and elements that no
   source leads to are left out.
3. **An engine** checks, plays, measures or imports a plan. `engine.api` is its face. `engine.local` does the work in this
   process. `engine.supervisor` offers the same face and does it in child processes, so a plugin that crashes or hangs
   cannot take the window with it. A test suite holds both to the same contract.
4. **An answer** comes back as plain values: which element failed and why, the format on every link, what was measured.

## What a check does

A check is not a guess from pad descriptions. It builds the pipeline, starts it until every link has agreed on a format, and
stops it. An output that leads nowhere gets a temporary end, so an unfinished pipeline can be checked too. Video sinks draw
into a window that is never shown (`gst.unseen`), and an element that writes a file or sends over the network takes what comes
and lets it go (`gst.standin`): a check, and an import that plays what it imports, write none of the pipeline's files. What a
run would stop at is still said: no file is named, its folder is not there. An add-on does in its own code what it wants, and
`nvinfer` keeps the model it makes. The module's test asks every installed element for a property that may name a file it
writes, and fails for one nobody has looked at. `engine.policy` holds how long each step may take.
When nothing comes in that time, `engine.silence` names the element it stopped at, by what came through each pad. A run says the
same sentence when something has given nothing for five seconds.
In a pipeline without a source nothing is waited for: it is a part, and the answer says which of its pads are free.

## What is measured

`gst.pipeline` counts what passes each pad with probes, 0.1 to 0.2 microseconds a visit. `engine.metrics` makes the numbers of
those counts, and a number nobody can know is left out rather than guessed.

## Processes

| Process | Started by | Why it is a process of its own |
|---|---|---|
| `gstpipestudio` | you | The window. It never waits for GStreamer. |
| `gps-engine-worker` | the window, `gps-edit`, `gps-mcp` | A crash or a hang in a plugin ends here. |
| `gps-mcp` | an AI client | It speaks the Model Context Protocol. With the window open it works on the document in front, over a socket only your user can open; the window decides what it may do. |

## Custom elements

One C++ file is the truth of a custom element. `forge.parts` says which of its parts are frozen (written from the
definition) and which are the author's. The script (`forge.script`) is a small Python-like language that becomes C++ in the
author's part, and the blocks (`forge.blocks`) are another view of the script. Whichever view is changed, the C++ file is
what changes, and `forge.workshop` builds, checks and installs it.

## Where a change goes

- **A new thing the program can do:** which decision does it hide? That is the new module. Give it a test, wire it in the
  program that needs it, and give the command line a use for it before the window.
- **A new rule for something that is there:** the module that owns it, and nowhere else. Every place that showed the old rule
  calls that module.
- **`a` needs something of `b`:** when `b` is lower, add it to `a`'s `DEPS`. When that makes a cycle, the shared part is a
  module of its own below both, or the program that wires them passes a function.
- **Something goes away:** first list who uses it (`grep -rn "<name>" src --include=CMakeLists.txt`). What has users stays until they
  do not need it.
