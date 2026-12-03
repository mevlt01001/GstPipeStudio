---
name: component-tree
description: Places, changes and removes modules in GstPipeStudio's module tree (Parnas' two structures: part-of folder tree and acyclic uses DAG) so every module has one job, one home and downward dependencies. Use before adding a feature, class, file or folder, before making one module use another, before removing or moving a module, and when check_architecture.py fails.
---

# Component Tree (Parnas' Two Structures)

GstPipeStudio separates two structures (see [modules.md](../../../docs/architecture/modules.md)):
- **Module structure ("what is part of what"):** a tree of folders. Folders follow this tree only.
- **Uses structure ("who needs whom"):** an acyclic DAG declared in CMake `DEPS` (not a tree: one module may have several users).

Read this file and `references/` before changing structure:
- [rules.md](references/rules.md): the eight rules, OOP at three places, and why each rule exists.
- [shapes.md](references/shapes.md): leaf modules, composite/owner modules, polymorphic types modules, and C++ tool choices.
- [recipes.md](references/recipes.md): add, change, remove and move, step by step, with CMake lines.
- [components.md](../../../docs/architecture/components.md): the current tree printed by `python3 scripts/component_tree.py`.

## The rules in short

1. **One module = one folder, one CMake target, one job** stated on its header's first line: `// name.h – <job>.` A job
   sentence that needs "and" is two modules.
2. **Folders follow "what is part of what" only** — never by who uses a module.
3. **Uses structure is an acyclic DAG (`DEPS`):** `level 0` = uses nothing; `level = 1 + max(level of used modules)`.
   No cycles, never use a module above you, and never use one of your own folder ancestors. Printed with `--levels`.
4. **No private-part lock-in:** a module used by one module today may gain more users later; `PARTS` stay linkable by
   additional users.
5. **Owner wiring & OOP:** siblings that cooperate at runtime are wired by their owner (interface, callback, or signal).
   OOP rules apply between modules (ADP, SDP, CCP), at a module's face (information hiding, DIP, ISP, LSP), and inside
   a module (SRP, encapsulation, Law of Demeter).
6. **Types:** a polymorphic type (base with variants) is its own types module; variants derive from it in their own
   modules. A non-polymorphic type lives in the module it is part of.
7. **Qt rule:** modules used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`, `gps-monitor`,
   `gps-import`, `gstgpsconf` — today `pipeline/` and `gstreamer/`, plus `sdk/`) never link or include Qt.
8. **Stateless shared modules:** shared modules keep no application state (settings, user folders, environment
   variables); the process owner reads them and passes them down.

## Before any change: four questions

Answer them in your reply before editing. If one has no clear answer, stop and ask the user.

1. **Scope:** adding or changing → which product pillar does it serve? ([product-scope.md](../../rules/product-scope.md));
   removing → what stops working, and who still uses it?
2. **Job:** what is the one sentence (`// name.h – <job>.`) of the new or changed module? If it needs "and", split it.
3. **Home ("what is part of what"):** what whole does it belong to?
   - part of one composite module → a subfolder under that module;
   - polymorphic type (base + variants) → a types module for the base, and separate modules for variants;
   - non-polymorphic type → inside the module it is part of.
4. **Uses ("who needs whom"):** what modules does it need in `DEPS`? Verify: no cycles, no folder ancestor, and Qt-free
   if reachable from engine programs.

## Doing it

- **Add** a module, child part, or polymorphic variant: [recipes.md#add](references/recipes.md#add).
- **Change** a module's dependencies: [recipes.md#change](references/recipes.md#change).
- **Remove** a module: [recipes.md#remove](references/recipes.md#remove). Never remove what still has users.
- **Move** a module to its right home: [recipes.md#move](references/recipes.md#move). Pure moves are commits of their own.

## Finish & Verify

- **Test what changed:** a new module gets its own test; a changed module gets a new case in its test.
- **One rule, one owner:** when a rule lives in one module, every caller uses it instead of duplicating it.
- **The map:** after adding, moving or removing a module, run `python3 scripts/component_tree.py` and update section 3 of
  [components.md](../../../docs/architecture/components.md).

```sh
python3 scripts/check_agents_governance.py
python3 scripts/check_architecture.py
python3 scripts/check_architecture.py --levels | head -n 20
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && python3 scripts/affected_tests.py --run'
```

Full suite before finishing (always `-j4`):
`docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && cd build-docker-deepstream && ctest -j4 --output-on-failure'`.

## Never

- Never add a base class or interface that only one class implements and no test fakes ("speculative generality").
- Never put two jobs in one module to avoid a new folder, and never split one job over two modules.
- Never mix `git mv` with code edits in one commit; never add `Co-Authored-By` or AI trailers.
