# Node shapes and families

## The three shapes

| Shape | The node's own code | Its children | CMake | Examples here |
|---|---|---|---|---|
| **Owner** (Facade / Composite) | the class that puts the parts together; the only thing others include | private **parts**, used only by it | `gps_component(<t> DEPS ... PARTS a b)` | `Document`, `Controller`, `MainWindow`, the module compiler |
| **Family** | the **base** (abstract class or interface) every member derives from or implements | **members**, variants of one thing | `gps_family(<t> DEPS ... MEMBERS a b)` | `SaveTarget`, `IMcpTool` tools, `ComponentProvider`, drawer pages |
| **Level** | its `contracts/` (Protocol Classes) | nodes and the **foundation** (parts shared by several owners) | `gps_node(<t> ...)` | `core` … `gui` |

The owner never uses its owner; the base never uses a member; a member never uses another member.

## Finding a family (it is found, not invented)

Parts form a family when they hide one common secret (Parnas). The secret shows as at least one of:
1. **One contract:** a user treats them as one type (`for (DrawerPage* p : pages)`, a registry of `IMcpTool`).
2. **Shared code:** the same steps are written in each; the base holds them once (Template Method).
3. **One owner:** they are all parts of one whole – then they are the owner's parts, not a family.

Being "the same kind of thing" (all widgets, all helpers, all "controls") is **not** evidence; Constantine calls it
logical cohesion, the weak kind. Example from this repo: `propertyeditor` and `capsfieldeditor` both edit one value and
go back to its default, and three pages use both → family `ValueEditor`. `spinner` is used only by
`validationindicator` → it is that owner's part, not a "control".

A family whose base was never written leaves no inheritance edge, so look for its traces too: a `switch` or `if`
chain on one kind in several functions, the same lines in two files, one change that must touch several files, class
names that end alike. Each trace is only a candidate; hold it to the evidence above, and write the outcome (family,
value type, one owner, or rejected with its reason) in [module-guide.md](../../../../docs/architecture/module-guide.md)
section 7.

If the evidence is missing, do not write an empty base class; put each part with its real owner or in the foundation.

## Which C++ tool, when

| Situation | Use | Why |
|---|---|---|
| Variants chosen at run time, list open (new ones will come) | interface / abstract base | adding a variant changes no existing code (OCP) |
| Variants form a closed, known set | `std::variant` + `std::visit` | no virtual calls or heap; the compiler lists every place a new variant must be handled |
| A lower part must ask its owner one or two things | `std::function` callback | lighter than an interface class |
| A part only announces that something happened | Qt signal | it never knows who listens |
| Type known at compile time, speed matters | template / CRTP | static polymorphism |
| Variants share one workflow, differ in steps | abstract base with the workflow (Template Method) | the workflow lives once (DRY) |
| Only data | `struct` value type | no hierarchy needed |

An interface is worth writing only when a second implementation exists or a test fakes it, or when it inverts a
dependency (R5). Interfaces in `contracts/` also follow [oop-architecture.md](../../../rules/oop-architecture.md):
no data members, virtual destructor, at most 8 pure virtual functions, name starts with `I`.
