# GstPipeStudio coding style

The rules below hold for all of the repository. Where v3 (`v3/`) differs, [v3: the Google C++ style](#v3-the-google-c-style) says so;
the C++17, formatting and naming rules here are v2's (`gstpipestudio/`).

## Responsibility and dependency direction

| Responsibility | Owner |
| --- | --- |
| Construct the desktop application, its services and its window | `GstPipeStudio` |
| Document use cases, validation and run coordination, persistence and component libraries | Application layer |
| Authored graph, topology rules, pad addresses, edits, undo/redo and template instance semantics | `Pipeline` |
| Native pipelines, properties, pad binding and telemetry | `GstEngine` |
| Widgets, selection and animation, dialogs, command wiring and error presentation | `GUI` |

- Apply encapsulation. A class that owns an invariant keeps its mutable state private and exposes operations in the vocabulary of the feature. Use value types for snapshots, addresses, reports and independent data fields.
- Give each rule one owner. Examples include graph validity, whether a document is dirty, which graph a run uses and how a template revision resolves. Other callers consume the owner's result. Keep syntax checks in codecs, domain checks in the model and error presentation in the GUI.
- Compose services at the application entry point and provide dependencies through constructors. Keep service lookup local to a typed collection of interchangeable providers. A document or widget receives the dependencies it uses.
- The application layer may use Qt Core and Qt Gui for integration. Qt Widgets belongs to the GUI. Pipeline stays independent of Qt and GStreamer. Native GStreamer objects stay in GstEngine and its native entry points.

## Interfaces and extension points

- Follow John Lakos's Protocol Class rules for `<level>/contracts/*.h` (`INTERFACE` CMake targets): zero non-static data members, `virtual ~IName() = default;`, and at most 8 pure virtual (`= 0`) methods.
- **Extension Gate (OCP/ISP):** Never bloat an existing locked Protocol Class. Either derive a new concrete implementation in its own submodule (`IMcpTool` under `app/mcp/tools/`, `IAction`, `IExecutionBackend`, `SaveTarget`, `ComponentCatalog`, `IComponentLibrary`) and register it via `ExtensionRegistry<T>` at the Composition Root, or add a new narrow Capability Protocol Class + submodule.
- Keep templates first-class. Preserve revision, nested instance, parameter and boundary-pad semantics. Custom element providers use the same component discovery and placement path. A provider owns its specialized behavior and reports its supported operations.
- Treat a protocol or file format as a compatibility boundary. Verify previously saved files and normal entry points before changing it. A single in-memory rule may have different diagnostics at different boundaries.
- Tag colocated module tests (`<level>/tests/`) with CTest `LABELS` (`core`, `unit`, `engine.*`, `application`, `gui`, `governance`) and keep pure `git mv` commits separate from logic edits (recording move SHAs in `.git-blame-ignore-revs`).

## Branching and configuration

- Keep control flow small and local. A feature variant registers behavior once at its owner. Prefer an interface when variants own state or resources. Use a typed function table when variants differ by operations on values. One registration includes the variant's behavior and metadata, such as selection, defaults and comparison.
- Review branches introduced by a change regardless of syntax. Repeated checks for a concrete type, mode, capability or configuration value usually identify a decision that belongs with the selected behavior. Replace the repeated decision at its owner and route existing callers through it.
- Keep conditions where they express an invariant, an input guard, an error or an explicit transition in a closed state machine. Track branch counts as a review signal. A count alone cannot establish whether a condition is necessary.
- Locate settings at the owner of the behavior they influence. Expose meaningful choices through typed constructor options. Read environment variables, persisted preferences or command arguments in the relevant adapter. Validate values at that boundary and inject the result. Use private state for invariants, lifecycle and resource ownership.
- Use one persisted representation and one in-memory owner per concept. Delete a compatibility path when support for that version is retired. Identify affected formats and check file ownership before removal. A shared code path for current behavior should have tests for its normal and failure cases.

## Ownership and work across threads

- Use scoped values and RAII for files, processes and native references. Use a Qt parent for parent-owned objects or `std::unique_ptr` for exclusive C++ ownership. Use shared ownership only when multiple owners must independently keep the object alive. Raw pointers and references are borrowed.
- A queued callback has a context whose lifetime bounds the work. Guard borrowed objects that may disappear independently with `QPointer` or the appropriate weak reference. Send values or snapshots across threads. Tag results with the document revision or run ID, and reject stale results before changing state.
- Make graph edits atomic through GraphEditor. For multi-file writes, account for failure between files and report the resulting state. Keep the active authored graph separate from runtime observations and temporary execution snapshots.

## Formatting and review

- v2: follow the root `.clang-format` and `.editorconfig`. Use four-space indentation, a 140-column C++ limit, left-aligned pointer markers, `PascalCase` types, `camelCase` functions and variables, and a trailing underscore on private data members. Keep existing public naming contracts and GStreamer C entry points.
- Keep functions at one level of responsibility and name the states they handle. Prefer a scoped enum for a closed state set. Write comments for constraints such as pad identity or ownership and remove comments made stale by the change.
- Cover regressions at the smallest relevant boundary. Exercise a shared graph rule through each entry point that changed, and test async cancellation, stale results, or partial writes when the change touches those paths. Run the prescribed Docker build and test commands in [AGENTS.md](../../AGENTS.md).

## v3: the Google C++ style

v3 follows the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) in full. A tool owns each rule, and
a rule no tool checks is a review item. The plan, the measurements and the decisions are in
[docs/v3/style-google.md](../v3/style-google.md).

| Rule | Owner |
| --- | --- |
| C++20, no exceptions (`-fno-exceptions`) | `v3/CMakeLists.txt`, `gps_cxx()` in `v3/cmake/module.cmake` |
| Format: 2 spaces, 80 columns | `v3/.clang-format` |
| Names; include what you use; no `<filesystem>`, `<ratio>`, `<cfenv>`; `int64_t`, not `long`; no `using namespace`; copy operations stated; `override` | `v3/.clang-tidy` (every finding is an error) |
| A module includes only the headers of its `DEPS` and `LIBS` | the module map CMake writes from `DEPS` and `LIBS`, read by clang's layering check |
| File names, the job line, the license line, include guards, levels without cycles, no unused `DEPS`, GStreamer only in `gst.*`, Qt only in `qtui`, `ui.*` and `gates.gstpipestudio` | `v3/scripts/check_uses.py` |

- Names: types and functions `PascalCase`; `snake_case` only for accessors, `set_*` mutators and a function whose `PascalCase`
  name is a type's. clang-tidy cannot tell an accessor, so `v3/.clang-tidy` lists them by name: add a new one there. Variables
  `snake_case`, class members with a trailing `_`, constants and enumerators `kName`, macros `GPS_`.
- External contracts keep their names: the command line, JSON keys, `.conf` files, MCP names, the `sdk/` faces and the files
  generated for users (`<id>.cpp`, `example_host.cpp`, `src/pipeline.cpp`).
- Run `v3/scripts/lint.sh` (the files changed since `HEAD`) or `v3/scripts/lint.sh --all` before a commit; `GPS_LINT=ON`
  runs the same checks while CMake builds. The tools are in the Docker development image
  (`scripts/check_lint_tools.sh`).
- `v3/scripts/diagrams.sh` makes the PlantUML diagrams of `docs/v3/diagrams/` from the code (`v3/.clang-uml`); commit
  them with the change that moved them. CI (`.github/workflows/v3-check.yaml`) runs the build, the tests, `lint.sh --all`
  and `diagrams.sh --check`.

## Changes to these rules

Propose a change to this style or the root repository instructions in a dedicated change. Explain the original constraint, the concrete design problem, the proposed rule, affected entry points and the evidence required to verify it. Obtain maintainer approval before applying the new rule to feature implementation.

## References

- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html), v3's style.
- [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines) rules C.2, C.9, C.120–C.129 and R.1–R.21.
- [Composition Root](https://blog.ploeh.dk/2011/07/28/CompositionRoot/) by Mark Seemann.
- [Qt Object Trees and Ownership](https://doc.qt.io/qt-6/objecttrees.html) and [Signals and Slots](https://doc.qt.io/qt-6/signalsandslots.html).
