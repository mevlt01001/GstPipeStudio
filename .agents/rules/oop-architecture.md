# OOP & Physical Architecture Rules

## 1. Protocol Classes (`I...`)
Every abstract Protocol Class header (`class I<Name>`) must obey:
- **Zero Non-Static Data Members:** Interfaces hold no state.
- **Virtual Destructor:** Declare `virtual ~IClassName() = default;`.
- **Narrow Surface (ISP):** At most **8 pure virtual methods (`= 0`)** per interface.
- **Polymorphic Types:** A polymorphic type is its own types module; variants derive from it in their own modules.
- **Naming:** Prefix abstract protocol classes with `I` (`IModule`, `IFactoryInspector`, `IMcpTool`).

## 2. Extension Gate: Submodule Over Interface Bloat (OCP)
When adding a new feature:
1. Check if an existing Protocol Class (`IModule`, `IMcpTool`, `IPipelineExporter`, `IAction`, `IExecutionBackend`, `ComponentProvider`, `SaveTarget`, `layout::Engine`, `IExplorerSource`) already models the capability. If yes, **add a new concrete implementation class in its own module** and register it at the owner or composition root.
2. If the new capability does not fit any existing interface, **do not add methods to an existing Protocol Class** if existing implementations do not need them. Instead, define a **new narrow Capability Protocol Class** in its own types module and implement it in a new module.

## 3. Owner Wiring & Dependency Injection
- Siblings that must cooperate at runtime are wired by their owner (interface, callback, or signal); see `.agents/skills/component-tree/`.
- Wire concrete implementations to contracts at the owner or composition root (`AppServices`, `GstPipeStudio`, `McpServerCore::registerTool`, or root gates).
- Tests live in `<top>/tests/` (or module `tests/`), tagged with CTest `LABELS` (`core`, `unit` for `pipeline`, `engine` for `gstreamer`, `application` for `studio`, `gui`).
