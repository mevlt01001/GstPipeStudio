---
name: parnas-architecture
description: Applies David Parnas's information-hiding, three-structure, program-family, and anti-aging methodology to decompose, audit, and refactor GstPipeStudio modules and community extension seams. Use when designing new subsystems, auditing modularity, removing dead or speculative abstractions, or planning multi-phase architectural cleanup.
---

# Parnas Architecture

Apply David Parnas's 1972–1994 engineering discipline to keep GstPipeStudio's modules small, secret-hiding, contract-tested, and open to community extension without structural aging.

This skill complements [component-tree](../component-tree/SKILL.md) (folder placement and CMake `DEPS` recipes), [architecture-audit](../architecture-audit/SKILL.md) (mechanical fitness checks), and [add-feature-module](../add-feature-module/SKILL.md) (new feature gates).

## Core Criteria

1. **One Secret per Module (1972):** Decompose by *likely-to-change design decisions* (data representation, external protocol, hardware/library quirk, UI flow), never by flowchart execution order. If a header's first-line job (`// name.h – <job>.`) needs "and", split the module.
2. **Three Distinct Structures (1974):**
   - **Module structure ("what is part of what"):** folder tree only (`pipeline/`, `gstreamer/`, `studio/`, `gui/`, `sdk/`).
   - **Uses structure ("who needs whom"):** acyclic CMake `DEPS` DAG (`level = 1 + max(used)`). Never use a folder ancestor or a higher-level module.
   - **Process/runtime structure:** threads, signals, callbacks, and IPC wired by the owner—never inferred from folder nesting.
3. **A-7E Secret Taxonomy (1985):** Classify every module into one primary category—see [principles.md](references/principles.md):
   - *Hardware / Platform-Hiding* (GStreamer, POSIX files, QuickJS/ELK, Qt theme/windowing)
   - *Behavior-Hiding* (requirements-driven document flows, Explorer, MCP tools, drawer pages)
   - *Software-Decision* (internal graph model, layout algorithms, wire JSON, box placement)
4. **Program Families & Subsets (1976 / 1979):** Keep useful minimal subsets buildable independently (`pipeline;gstreamer` Qt-free engine CLI + plugin; headless `studio` MCP/export without `gui`).
5. **Fake a Rational Design Process & Resist Aging (1986 / 1994):** Keep [modules.md](../../../docs/architecture/modules.md) and [components.md](../../../docs/architecture/components.md) synchronized with disk reality, lock behavior behind `ctest -L contract`, and eliminate bypasses, `dynamic_cast` probes, and header leaks before they calcify.

## Community Extension Seams

Keep open extension points narrow (`<= 8` pure virtual methods, zero data members, `I...` prefix for pure C++ interfaces) and backed by a `tests/*contract.h` suite:
- **Pipeline / Engine:** `gps::IExecutionBackend`, `gps::IAction`, `sdk/element` archetypes (`SourceElement`, `SinkElement`, `TransformElement`, `VideoFilterElement`, `AudioFilterElement`).
- **Studio / Agent:** `IMcpTool` (`ExtensionRegistry`), `IPipelineExporter`, `ComponentCatalog`, `IComponentLibrary`, `IComponentDocuments`, `SaveTarget`.
- **GUI:** `DrawerPage`, `ExplorerSource`, canvas host protocols (`PadHost`, `LinkHost`, `DragHost`, `BoxHost`, `FrameHost`).

## Workflow

1. **Measure first:** Inventory callers (`git grep -n`), CMake `DEPS`, and computed levels (`python3 scripts/check_architecture.py --levels`).
2. **Protect with contracts:** Ensure every abstraction being changed has a contract suite (`ctest -L contract`) before touching production code. See [refactoring-playbook.md](references/refactoring-playbook.md).
3. **Refactor in small commits:** Use Strangler Fig when splitting wide faces, keep pure `git mv` separate from logic edits, and avoid `Co-Authored-By` or AI trailers.
4. **Verify mechanically after each phase:**
   ```sh
   python3 scripts/check_agents_governance.py && python3 scripts/check_architecture.py
   docker/dev.sh deepstream 'cmake -U GPS_DIRS -S . -B build-docker-deepstream && cmake --build build-docker-deepstream -j4 && cd build-docker-deepstream && ctest -j4 --output-on-failure && ctest -L contract --output-on-failure'
   ```
