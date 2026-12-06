# David Parnas's Modularity Principles Applied to GstPipeStudio

## 1. Foundational Papers & Practical Rules

| Paper | Core Idea | GstPipeStudio Rule |
|---|---|---|
| **Criteria To Be Used in Decomposing Systems into Modules (1972)** | Modules hide *design decisions likely to change* (secrets), not execution steps. | Every folder has one header job line (`// name.h – <job>.`) and hides its internal structs/includes. |
| **A Technique for Software Module Specification (1972)** | Specify modules by externally visible effects and contracts, independent of implementation. | Abstract faces carry `tests/<name>contract.h` suites testing only interface promises. |
| **On a 'Buzzword': Hierarchical Structure (1974)** | Separate *part-of* (module tree), *uses* (dependency DAG), and *control/process* (calls/threads). | Folders = part-of; CMake `DEPS` = acyclic uses; owners wire runtime callbacks/signals. |
| **Design and Development of Program Families (1976)** | Design common core + minimal-increment family members rather than one monolith. | `pipeline/` + `gstreamer/` + `sdk/` form the Qt-free family; `studio/` adds headless editing/MCP; `gui/` adds Widgets. |
| **Designing Software for Ease of Extension and Contraction (1979)** | Contraction (removing a feature or building a subset) must touch as few modules as possible; avoid loops in `uses`. | `-DGPS_DIRS="pipeline;gstreamer"` builds all 5 CLI tools and `gstgpsconf` with zero Qt. |
| **The Modular Structure of Complex Systems — A-7E (1985)** | Partition secrets into Hardware-Hiding, Behavior-Hiding, and Software-Decision modules. | See taxonomy below. |
| **A Rational Design Process: How and Why to Fake It (1986)** | Document the system *as if* derived cleanly from requirements: Module Guide + Abstract Interfaces. | Keep `docs/architecture/components.md` (`scripts/component_tree.py`) and `AGENTS.md` current after every structural edit. |
| **Software Aging (1994)** | Unplanned patches ("ignorant surgery") erode boundaries, duplicate rules, and create bloated classes. | Fight aging continuously via `check_architecture.py`, ISP splits, and dead-code removal. |

## 2. A-7E Three-Axis Secret Taxonomy in GstPipeStudio

- **Hardware / Platform-Hiding:**
  - Media engine & device APIs: `gstreamer/` (`inspect`, `import`, `build`, `telemetry`, `session`, `gst_engine`), `sdk/element/`, `sdk/runtime/`.
  - OS / POSIX / External runtime: `pipeline/files/`, `studio/layout/elk/` (QuickJS + elkjs), `studio/helperclient/`, `gui/base/theme/`, `gui/base/icons/`.
- **Behavior-Hiding:**
  - User-facing requirements & workflows: `studio/documents/`, `studio/templates/`, `studio/plugins/`, `studio/agents/tools/`, `gui/explorer/`, `gui/document/`, `gui/dialogs/`.
- **Software-Decision:**
  - Internal models, codecs, and algorithms: `pipeline/graph/`, `pipeline/conf/`, `pipeline/capstext/`, `pipeline/names/`, `pipeline/wire/`, `studio/boxplacement/`.

## 3. Rules for Community-Friendly Extension Modules

1. **Own module per variant:** Never branch on `kind` strings or enums across 3+ files. Define a narrow protocol (`<= 8` pure virtuals) and place each variant in its own submodule.
2. **No speculative generality:** Do not introduce an abstract interface for a single implementation without a real DIP cycle-break or test double. Prefer `std::function` for single-method seams.
3. **No bypass tables:** Never work around an interface with side-channel maps (e.g., `libraryFiles_`) or `dynamic_cast`; either extend the right narrow face or give the owner a dedicated flow.
4. **Zero global/env state in shared modules:** Read `QSettings`, `QStandardPaths`, and environment variables at the process gate (`main.cpp`, `gps-*.cpp`) and pass typed structs down.
