# GstPipeStudio Repository Constitution

Read [Product Vision](docs/PRODUCT_VISION.md), [Architecture](docs/architecture/README.md), and [Coding Style](docs/development/coding-style.md) before changing code.

## 1. Pitchfork + Lakos 8-Level Physical Dependency DAG

Dependencies flow strictly downward (cycles are forbidden and enforced by `scripts/check_architecture.py`):

- **Level 0 — `src/core`**: Pure C++17 contracts and `ExtensionRegistry<T>`. Zero Qt, zero GStreamer.
- **Level 1 — `src/pipeline` | `sdk/element` | `sdk/runtime`**:
  - `src/pipeline`: Pure C++17 `Graph`, `GraphEditor`, `.conf` codec, templates. Zero Qt, zero GStreamer.
  - `sdk/element`: Standalone C++17 `GstElement` SDK. Zero Qt, zero `src/` headers.
  - `sdk/runtime`: Standalone C99/C++17 `.so` host loader (`dlopen`). Zero Qt, zero `src/` headers.
- **Level 2 — `src/engine/contracts`**: Pure C++17 `INTERFACE` Protocol Classes + `src/pipeline`. Zero Qt, zero `<gst/...>`.
- **Level 3 — `src/engine/{gst,inspector,builder,run,gst_engine,importer}`**: Implements `src/engine/contracts` using GStreamer. Zero Qt; inside the level, dependencies go down the component tree only (`docs/architecture/components.md`).
- **Level 4 — `src/app/contracts`**: `INTERFACE` Protocol Classes (`src/core` + `src/pipeline` + Qt Core/Gui). Zero `QtWidgets`, zero `<gst/...>`.
- **Level 5 — `src/app/{model,services,persistence,plugins,compiler,controller,layout,mcp}`**: Application use cases (Qt Core/Gui/Network). Zero `QtWidgets`, zero `<gst/...>`.
- **Level 6 — `src/gui/{contracts,canvas,explorer,pages,widgets,shell}`**: Presentation (`src/app` + Qt6 Widgets). Zero `<gst/...>`.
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
