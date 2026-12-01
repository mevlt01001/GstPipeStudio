# OOP & Physical Architecture Rules

## 1. Lakos Levelized Protocol Classes (`contracts/`)
Every contract header under `src/*/contracts/*.h` must obey John Lakos's Protocol Class rules:
- **Zero Non-Static Data Members:** Interfaces hold no state.
- **Virtual Destructor:** Declare `virtual ~IClassName() = default;`.
- **Narrow Surface (ISP):** At most **8 pure virtual methods (`= 0`)** per interface.
- **Zero Upward or Heavy Dependencies:** `contracts/` targets are CMake `INTERFACE` libraries with no dependency on concrete sibling implementations, `QtWidgets`, or `<gst/...>`.
- **Naming:** Prefix abstract protocol classes with `I` (`IModule`, `IFactoryInspector`, `IMcpTool`).

## 2. Extension Gate: Submodule Over Interface Bloat (OCP)
When adding a new feature:
1. Check if an existing Protocol Class (`IModule`, `IMcpTool`, `IPipelineExporter`, `IAction`, `IExecutionBackend`, `ComponentProvider`, `SaveTarget`, `layout::Engine`, `IExplorerSource`) already models the capability. If yes, **add a new concrete implementation class in its own submodule** and register it at the Composition Root.
2. If the new capability does not fit any existing interface, **do not add methods to a locked Protocol Class** if existing implementations do not need them. Instead, define a **new narrow Capability Protocol Class** in `contracts/` and implement it in a new submodule.

## 3. Sibling Isolation & Dependency Injection
- Sibling submodules inside `src/engine/*` or `src/app/*` communicate through `contracts/` or narrow public headers; never bypass layer boundaries.
- Wire concrete implementations to contracts only at the Composition Root (`AppServices`, `GstPipeStudio`, `McpServerCore::registerTool`, or `apps/*/main.cpp`).
- Colocate unit tests with each module (`src/<unit>/tests/`) and tag every CTest with hierarchical `LABELS` (e.g., `core`, `pipeline`, `engine.telemetry`, `app.mcp`, `gui`).
