---
name: add-feature-module
description: Guides adding a new feature or capability to GstPipeStudio using the Product Scope Gate, Lakos Protocol Class rules, submodule isolation, and label-scoped unit tests. Use when implementing any new feature, tool, exporter, backend, or UI capability.
---

# Add Feature Module

Follow these gates in order before writing production code.

## Step 0: Product Scope Gate
Verify the feature directly serves at least one core pillar in [product-scope.md](../../rules/product-scope.md):
- Visual/AI stream design, live telemetry/observability, `sdk/element` custom nodes, or `sdk/runtime` `.so`/C++ export.
- If it builds a domain-specific vertical UI, ML trainer, NLE, or mandatory cloud service, **stop and reject/redirect** it out of core.

## Step 1: OCP / ISP Decision Gate
Ask: *"Can this feature be implemented as a new concrete class behind an existing Protocol Class (`IModule`, `IMcpTool`, `IPipelineExporter`, `IAction`, `IExecutionBackend`, `ComponentProvider`, `SaveTarget`, `layout::Engine`, `IExplorerSource`), or does it need a new narrow Capability Protocol Class?"*
- **NEVER** add unrelated methods to an existing locked `contracts/*.h` interface.
- If a new contract is required, create a pure C++ interface with zero data members, `virtual ~IName() = default;`, and `<= 8` pure virtual methods. See [protocol-template.md](./references/protocol-template.md).

## Step 2: Submodule Placement & Composition Root Wiring
1. Place the implementation in the lowest valid DAG level (`src/core`, `src/pipeline`, `src/engine/<submod>`, `src/app/<submod>`, or `src/gui/<submod>`).
2. Register new source files in that layer's `CMakeLists.txt`.
3. Wire the concrete class at the Composition Root (`AppServices`, `McpServerCore`, `GstPipeStudio`, or `apps/*/main.cpp`).

## Step 3: Scoped Tests & Fitness Verification
1. Add a focused unit test in `src/<layer>/tests/` with CTest `LABELS`.
2. Run governance and architecture checks, then run the full DeepStream Docker CTest suite:
   ```sh
   python3 scripts/check_agents_governance.py && python3 scripts/check_architecture.py
   ```
