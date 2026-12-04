# Module Shapes and Types

## Module shapes in CMake

| Shape | What it is | CMake | Notes |
|---|---|---|---|
| **Leaf module** | One folder with its header/source and `tests/` | `gps_component(<t> [QT] DEPS ...)` | One job (`// name.h – <job>.`). |
| **Composite / Owner module** | A module with child submodules in subfolders | `gps_component(<t> [QT] DEPS ... PARTS a b)` | `PARTS` are linked publicly (`PUBLIC`/`INTERFACE`), so a second user can also link them later. |
| **Polymorphic types + variants** | A base/interface module and its derived variant modules | `gps_family(<t> [QT] DEPS ... MEMBERS a b)` (or standalone base + variant `gps_component`s) | Base (`<t>_base`) never uses a member; members derive from the base. |
| **Grouping node** | Folder aggregating child targets | `gps_node(<t> <child>...)` | No code of its own; convenience target only. |

## Polymorphic vs non-polymorphic types (Rule 6)

- **Polymorphic type (base with variants):** lives in its own types module; each variant derives from it in its own
  module (for example, `SaveTarget`, `ComponentCatalog`, `IComponentLibrary`, `IMcpTool`, `IAction`, `DrawerPage`, `ExplorerSource`).
- **Non-polymorphic type:** lives in the module it is part of — not extracted into a separate "types" or "vocabulary"
  grab-bag unless it is genuinely its own domain module.
- **Finding a family (evidence, not guesswork):** variants share one contract used polymorphically, or share a workflow
  via Template Method. Grouping unrelated classes just because they are "all dialogs" or "all widgets" is logical
  cohesion, not a family.

## Which C++ tool, when

| Situation | Use | Why |
|---|---|---|
| Variants chosen at run time, list open (new ones will come) | interface / abstract base | adding a variant changes no existing code (OCP) |
| Variants form a closed, known set | `std::variant` + `std::visit` | no virtual calls or heap; compiler checks all cases |
| A lower module must ask its owner one or two things | `std::function` callback | lighter than an interface class |
| A module only announces that something happened | Qt signal | it never knows who listens |
| Type known at compile time, speed matters | template / CRTP | static polymorphism |
| Variants share one workflow, differ in steps | abstract base with Template Method | the workflow lives once |
| Only data | `struct` value type | no hierarchy needed |

An interface is worth writing only when a second implementation exists, a test fakes it, or it inverts a dependency.
Protocol Classes (`I...`) follow [oop-architecture.md](../../../rules/oop-architecture.md): zero non-static data members,
`virtual ~IName() = default;`, and at most 8 pure virtual functions.
