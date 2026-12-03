# Modules of modules

GstPipeStudio is one tree of modules. The repository root, `PipelineStudioGUI`, is a module too: the product.

## The rule

A module is a folder with one CMake target. It has a **face** (the headers in its folder) and an **inside** (its own
sources and its child folders).

1. A module uses **its own code**, the **faces of its direct children** and **libraries**. Nothing else: never a
   sibling, a grandchild, its owner or anything above it.
2. A module makes its children, owns them and does its job with them. When two children must work together, their
   owner puts them together: it takes what one gives and hands it to the other. A child never needs a sibling; if it
   seems to, the work is the owner's, the two are one module, or one is the other's child.
3. A **library** knows nothing of the tree: it is a tool every module may use, like `std`, Qt or GStreamer. Our own
   libraries are the product's language and the generic tools (`base/`, to become `lib/`) and the two SDKs (`sdk/`). A
   library uses only libraries. Nothing that holds the program's state or does one of its jobs is a library.

`scripts/check_architecture.py` checks the rule on every build. The uses that still break it are listed in
`scripts/architecture_siblings.txt`; the list only shrinks.

## The root

The root's own code is its **gates**, one source per program, and the code that puts its children together:

| Gate | Program |
|---|---|
| `main.cpp` | GstPipeStudio, the window |
| `gps-inspect`, `gps-update`, `gps-run`, `gps-import`, `gps-monitor` | the engine programs |
| `gps-mcp` | the agents' server |
| `gstgpsconf` | the GStreamer plugin |

Every program is made of the root's children only. The window reaches GStreamer through the engine programs, so
everything the window does can be done from outside as well.

## The children of the root

| Module | Job |
|---|---|
| `gstreamer/` | GStreamer in this process: what the registry knows, a launch text read in, a pipeline built, checked and run |
| `catalog/` | what this machine's GStreamer offers, asked once through the engine programs |
| `workspace/` | what lives on disk: settings, projects, history, backups, template and plugin folders |
| `document/` | one pipeline being edited: edits, checks, runs, the views of it |
| `plugins/` | custom elements: their spec, scaffold, toolchain and library |
| `export/` | a pipeline compiled into a module |
| `agents/` | the MCP server: tools, audit, clients |
| `window/` | the window: the shell, the document's view, the Explorer, the dialogs |

Each child is split the same way, down to leaves that use only libraries. The split of a module is written in its
own `AGENTS.md` when the module is reached.

## Order of work

From the leaves up, one module at a time; every step builds and passes the tests, and pure moves are committed apart
from code changes. A module is done when no line of the list names it.
