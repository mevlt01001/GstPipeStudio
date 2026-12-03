# Modularity Rules (Parnas' Two Structures)

Sources: Parnas, *On the Criteria To Be Used in Decomposing Systems into Modules* (1972); Parnas, *Designing Software for
Ease of Extension and Contraction* (1979); Parnas, Clements, Weiss, *The Modular Structure of Complex Systems* (1985);
Clements et al., *Documenting Software Architectures: Views and Beyond*; Martin, *Clean Architecture* (ADP, SDP, CCP).

## R1. Every node is a module with one job
One folder, one CMake target (`gps_component` or `gps_family`), and one job stated in one sentence on its header's first
line (`// name.h – <job>.`). A class's members are defined in its own module (`check_architecture.py` enforces this).
- *Why:* each module hides one design decision ("secret") so it changes for one reason.
- *Fix:* a module whose job sentence needs "and" is split; two files that cannot work apart belong in one module.

## R2. Module structure = "what is part of what" (a tree)
Folders follow the "part of" tree only. Choose a module's folder by what it belongs to, never by who uses it.

## R3. Uses structure = "who needs whom" (an acyclic DAG)
One module may have several users (`ElementView`, `Graph`, `Notice`). Declare uses in CMake `DEPS`.
- The uses graph has **no cycles** (`check_architecture.py` forbids cycles at component, module, and folder-node depth).
- A module uses only modules below it (`level 0` = uses nothing; `level = 1 + max(level of used modules)`), never a module
  above it and **never one of its own folder ancestors**.
- View computed levels with `python3 scripts/check_architecture.py --levels`.

## R4. No "private part" special case
A module used by one module today may gain more users later. `PARTS` are linked publicly so a second user can also link
them in `DEPS` without moving files or breaking the build.

## R5. Owner wiring and OOP at three places
Siblings that must cooperate at runtime are wired by their owner (interface, callback, or Qt signal):
- **Between modules:** ADP (acyclic dependencies), SDP (depend toward stability), CCP (what changes together lives together).
- **At a module's face:** information hiding, DIP (depend on abstractions), ISP (narrow Protocol Classes `<= 8` pure virtuals),
  LSP (substitutable variants).
- **Inside a module:** SRP, encapsulation, Law of Demeter.

## R6. Polymorphic vs non-polymorphic types
A polymorphic type (a base with variants) is its own types module; variants derive from it in their own modules. A
non-polymorphic type lives in the module it is part of.

## R7. Qt dependency rule
Modules used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`, `gps-monitor`, `gps-import`, and the
`gstgpsconf` plugin) never link or include Qt. Today these are `pipeline/` and `gstreamer/`, plus standalone `sdk/`.
Modules outside `gstreamer/` and `sdk/` never include `<gst/...>`.

## R8. Stateless shared modules
Shared modules (used by more than one module) keep no application state (`QSettings`, `QStandardPaths`, environment
variables). The process owner reads them and passes values down.
