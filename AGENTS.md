# GstPipeStudio Repository Constitution

## 0. Before you add, change, move or remove anything

Every node of the repository tree is a module; every module has one job and one home. Read
[docs/architecture/modules.md](docs/architecture/modules.md) and the [component-tree skill](.agents/skills/component-tree/SKILL.md)
before editing, and answer these four questions in your reply first:

1. **Scope:** what product pillar does it serve (adding, changing)? What stops working, and who still uses it (removing)?
2. **Job:** the one sentence on its header's first line (`// name.h – <job>.`). A sentence that needs "and" is two modules.
3. **Home (module structure — "what is part of what"):** folders follow the "part of" tree only, chosen by what a module
   belongs to, never by who uses it. A polymorphic type (base with variants) is its own types module and variants
   derive from it in their own modules; a non-polymorphic type lives in the module it is part of. Big existing classes
   (`Graph`, `Controller`, `MainWindow`) are not homes for new jobs.
4. **Uses (uses structure — "who needs whom"):** declared in CMake `DEPS` (not a tree: one module may have several
   users). No cycles; a module uses only lower-level modules (`level 0` = uses nothing, `level = 1 + max(used)`), never a
   module above it and never one of its own folder ancestors.

A shared rule has one owner and every place that showed it calls that owner; new or changed behaviour gets a test;
**a request to remove something that still has users, or a vague request ("seems unneeded"), is answered with the users
and a question, not with a deletion.**

Read [Product Vision](docs/PRODUCT_VISION.md), [Architecture](docs/architecture/README.md), and [Coding Style](docs/development/coding-style.md) before changing code.

## 1. Parnas' Two Structures: Module Tree & Uses DAG

1. **One module = one folder, one CMake target, one job** (`// name.h – <job>.`).
2. **Module structure ("what is part of what")** is a tree (`pipeline/`, `gstreamer/`, `studio/`, `gui/`,
   standalone `sdk/`, and root program gates). Folders follow this tree only.
3. **Uses structure ("who needs whom")** is an acyclic DAG declared in CMake `DEPS`, enforced by
   `scripts/check_architecture.py`, and printed by `scripts/check_architecture.py --levels`.
4. **No private-part lock-in:** `PARTS` remain linkable by additional users if needed later.
5. **Runtime wiring & OOP:** siblings that cooperate at runtime are wired by their owner (interface, callback, or
   signal). OOP rules apply between modules (ADP, SDP, CCP), at a module's face (information hiding, DIP, ISP, LSP), and
   inside a module (SRP, encapsulation, Law of Demeter).
6. **Types:** polymorphic types get their own types module; non-polymorphic types live in the module they belong to.
7. **Qt rule:** modules used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`, `gps-monitor`,
   `gps-import`, `gstgpsconf` — today `pipeline/` and `gstreamer/`, plus `sdk/`) never link or include Qt.
8. **Stateless shared modules:** shared modules keep no application state (settings, user folders, environment
   variables); the process owner reads them and passes them down.

## 2. Mandatory Decision Gates

1. **Scope Gate:** Every feature must directly serve designing, observing, extending (`sdk/element`), or compiling/exporting (`sdk/runtime`) real-time streaming pipelines. See `.agents/rules/product-scope.md`.
2. **Extension Gate (OCP/ISP):** Never bloat an existing Protocol Class (`I...`). Either derive a new concrete module from an existing contract, or add a new narrow Capability Protocol Class. See `.agents/rules/oop-architecture.md`.
3. **Git Traceability:** Never mix pure file moves (`git mv`) with logic edits in the same commit.

## 3. Verification

```sh
python3 scripts/check_agents_governance.py && python3 scripts/check_architecture.py
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && python3 scripts/affected_tests.py --run'
```

Full verification before finishing (always `-j4`):

```sh
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && cd build-docker-deepstream && ctest -j4 --output-on-failure'
```

v3 (`v3/`, Google C++ style, [coding style](docs/development/coding-style.md#v3-the-google-c-style)): build, every test,
`lint.sh` (format, clang-tidy, layering, `check_uses.py`; 0 findings) and the diagrams of `docs/v3/diagrams/`
(commit them when they change); CI runs the same (`.github/workflows/v3-check.yaml`):

```sh
docker/dev.sh deepstream 'cmake -S v3 -B build-docker-v3 -G Ninja -DGPS_REQUIRE_QT=ON && cmake --build build-docker-v3 -j4 && (cd build-docker-v3 && ctest -j4 --output-on-failure) && GPS_BUILD=build-docker-v3 v3/scripts/lint.sh --all && GPS_BUILD=build-docker-v3 v3/scripts/diagrams.sh'
```
