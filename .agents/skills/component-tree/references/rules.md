# Component tree rules

Sources: Parnas, *On the Criteria To Be Used in Decomposing Systems into Modules* (1972) and *Designing Software for
Ease of Extension and Contraction* (1979); Parnas, Clements, Weiss, *The Modular Structure of Complex Systems* (1985,
the "module guide"); Clements et al., *Documenting Software Architectures: Views and Beyond* (decomposition, uses and
layered views); Lakos, *Large-Scale C++* Vol. I and Bloomberg BDE (components, packages, declared dependencies);
Constantine and Yourdon, *Structured Design* (cohesion).

Three relations are kept apart (Views and Beyond):
- **is part of** – the tree: leaf, owner, family, level (`PARTS`, `MEMBERS`, folders);
- **uses** – the CMake `DEPS` and the `#include`s;
- **may use** – the rules below.

## R1. A leaf is one job

One `name.h` + `name.cpp`, one class (with all its members) or one set of free functions, one CMake target, one
sentence. A class's members are defined in its own component (`check_architecture.py` refuses otherwise).
- *Why:* a job is what changes for one reason (Parnas: each module hides one decision, its "secret").
- *Fix:* a leaf whose sentence needs "and" is split; two leaves that cannot be used one without the other are merged.

## R2. Every node has code and a shape

An **owner** puts its private parts together; a **family** is the base its members share; a **level** holds the
contracts, the nodes and the foundation. A folder for which no meaningful class can be written is not a node: its
contents belong to their real owners, family or the foundation. See [shapes.md](shapes.md).
- *Why:* a node is the one class the outside talks to; it is the "wrapper" a developer needs to know, not its parts.

## R3. Siblings never use each other

Two parts of one owner, two members of one family, two nodes of one level: none includes or links the other.
- *Why:* siblings can then be added, changed, tested and removed alone (Parnas 1979: extension and contraction).
- *Fix:* the owner wires them (interface, callback or signal passed in), or what both need moves down to the
  foundation, or one is really a part of the other.

## R4. A part is private to its owner

Only the owner includes a part's header. `PARTS` links the part `PRIVATE`, so nobody else can even find the header.
- *Why:* the owner can then replace or remove a part without touching anyone else.
- *Fix:* if a second class needs the part, the part is shared: it moves down to the foundation (or to the lowest
  level both reach), and both use it from there.

## R5. Dependencies go down only

A part may use: its own parts, its family's base (members only), its level's foundation and contracts, and anything of a
lower level. Never its owner, a sibling, or a higher level. No cycle anywhere (`check_architecture.py`, cycle list
`scripts/architecture_cycles.txt` only shrinks).
- *Why:* every change is then tested by itself and what is above it (`scripts/affected_tests.py`), nothing below.
- *Fix:* when a lower part must call up, it defines a narrow interface (or takes a callback, or emits a signal) and the
  upper one implements or connects it (dependency inversion; `canvashost.h`, `ChainCanvas`, `Workspace` do this).

## R6. One rule, one owner, no exceptions

When a rule needs a special case, the rule measures the wrong thing; rewrite the owner so the case falls out of it
(example: "unsaved" = what Save would write differs from what was saved, with no empty-canvas exception).

## R7. Each level's limits (AGENTS.md section 1)

`core`, `pipeline`, `engine/contracts`: no Qt, no GStreamer. `engine`: no Qt. `app`: no QtWidgets, no `<gst/...>`.
`gui`: no `<gst/...>`. `apps/*`: composition roots only. `contracts/` headers follow
[oop-architecture.md](../../../rules/oop-architecture.md).
