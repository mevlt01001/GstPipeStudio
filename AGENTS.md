# GstPipeStudio Repository Constitution

## 0. Before you add, change, move or remove anything

The repository is one tree of parts; every part has one job and one owner. Read the
[component-tree skill](.agents/skills/component-tree/SKILL.md) and its `references/` before editing, and write the
answers to these four questions in your reply first:

1. **Scope:** what product pillar does it serve (adding, changing)? What stops working, and who uses it (removing)?
2. **Job:** the one sentence the part does. A sentence that needs "and" is two parts.
3. **Home:** used by one class → a part of that class's owner node; variants of one thing → a member of their family;
   shared by several on one level → that level's foundation. A big existing class (`Graph`, `Controller`,
   `MainWindow`) is not a home for a new job.
4. **Uses:** everything it uses is below it. Never a sibling, never its owner, never a higher level.

Then: a shared rule has one owner and every place that showed it calls that owner; new or changed behaviour gets a
test; **a request to remove something that still has users, or a vague request ("seems unneeded"), is answered with
the users and a question, not with a deletion.**

Read [Product Vision](docs/PRODUCT_VISION.md), [Architecture](docs/architecture/README.md), and [Coding Style](docs/development/coding-style.md) before changing code.

## 1. Lakos 8-Level Physical Dependency DAG

Dependencies flow strictly downward (cycles are forbidden and enforced by `scripts/check_architecture.py`). Inside every level the code is a component tree, one folder and CMake target per component and a mainlib per node ([Component map](docs/architecture/components.md)):

- **Level 0 — `core`**: Pure C++17 contracts and `ExtensionRegistry<T>`. Zero Qt, zero GStreamer.
- **Level 1 — `pipeline` | `sdk/element` | `sdk/runtime`**:
  - `pipeline`: Pure C++17 `Graph`, `GraphEditor`, `.conf` codec, templates. Zero Qt, zero GStreamer.
  - `sdk/element`: Standalone C++17 `GstElement` SDK. Zero Qt, zero headers of `core`/`pipeline`/`engine`/`app`/`gui`.
  - `sdk/runtime`: Standalone C99/C++17 `.so` host loader (`dlopen`). Zero Qt, zero headers of `core`/`pipeline`/`engine`/`app`/`gui`.
- **Level 2 — `engine/contracts`**: Pure C++17 `INTERFACE` Protocol Classes + `pipeline`. Zero Qt, zero `<gst/...>`.
- **Level 3 — `engine/{gst,inspector,builder,run,gst_engine,importer}`**: Implements `engine/contracts` using GStreamer. Zero Qt; inside the level, dependencies go down the component tree only (`docs/architecture/components.md`).
- **Level 4 — `app/contracts`**: `INTERFACE` Protocol Classes (`core` + `pipeline` + Qt Core/Gui). Zero `QtWidgets`, zero `<gst/...>`.
- **Level 5 — `app/{model,paths,layout,settings,helpers,files,components,process,document,compiler,mcp,sessions}`**: Application use cases (Qt Core/Gui/Network); dependencies only go down (section 0). Zero `QtWidgets`, zero `<gst/...>`.
- **Level 6 — `gui/{contracts,style,controls,canvas,frames,pages,panes,dialogs,explorer,chrome,document,window}`**: Presentation (`app` + Qt6 Widgets); dependencies only go down (section 0). Zero `<gst/...>`.
- **Level 7 — `apps/{studio,cli,mcp,gst_plugin}`**: Thin Composition Roots wiring implementations to contracts.

## 2. Mandatory Decision Gates

1. **Scope Gate:** Every feature must directly serve designing, observing, extending (`sdk/element`), or compiling/exporting (`sdk/runtime`) real-time streaming pipelines. See `.agents/rules/product-scope.md`.
2. **Extension Gate (OCP/ISP):** Never bloat an existing locked Protocol Class in `contracts/`. Either derive a new concrete submodule from an existing contract, or add a new narrow Capability Protocol Class + submodule. See `.agents/rules/oop-architecture.md`.
3. **Git Traceability:** Never mix pure file moves (`git mv`) with logic edits in the same commit.

## 3. Verification

- After a change: only the tests it reaches (the changed targets and every target above that uses them):

```sh
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && python3 scripts/affected_tests.py --run'
```

- Full verification (required before finishing any task):

```sh
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && cd build-docker-deepstream && ctest --output-on-failure'
```

Build with `-j4`: an unbounded `-j` runs out of memory on a 16 GB machine.
