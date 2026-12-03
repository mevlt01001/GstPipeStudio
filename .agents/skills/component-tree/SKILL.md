---
name: component-tree
description: Places, changes and removes code in GstPipeStudio's component tree (leaves, owner nodes, family nodes, levels) so every part has one job, one home and dependencies that only go down. Use before adding a feature, class, file or folder, before making one part use another, before removing or moving a part, and when check_architecture.py or the build refuses an include.
---

# Component Tree

GstPipeStudio is one tree. Every part of it answers one question: **what is my job, and who owns me?**
Read this whole file before touching structure; the references hold the details.

- [rules.md](references/rules.md): the rules, why each exists, and how a violation is fixed.
- [shapes.md](references/shapes.md): the three node shapes, how to recognise a family, which C++ tool to use when.
- [recipes.md](references/recipes.md): add, change, remove and move, step by step, with the CMake lines.
- Where every part is going (shape, home, evidence, work): [module-guide.md](../../../docs/architecture/module-guide.md).
- The current tree with every leaf's job: [components.md](../../../docs/architecture/components.md) section 3
  (`python3 scripts/component_tree.py` prints it).

## The model in five sentences

1. A **leaf** is the smallest meaningful job: one `name.h` + `name.cpp` (same stem), one class or one set of free
   functions, said in one sentence on the header's first line: `// name.h – <job>.`
2. A **node** has code of its own and is one of two shapes: an **owner** (its class puts its private *parts* together,
   `gps_component(... PARTS ...)`) or a **family** (its class is the *base* its *members* share, `gps_family(...)`).
3. A **level** (`core`, `pipeline`, `engine`, `app`, `gui`) holds its `contracts/`, its nodes and its **foundation**: the
   parts that several owners share. `apps/` sits on top and wires everything.
4. Dependencies only go **down**: a part uses its own parts, its family's base, the foundation of its level and anything
   of a lower level. **Never a sibling, never its owner, never a higher level.**
5. Siblings that must cooperate never see each other: their **owner wires them** (it passes one to the other as an
   interface, a callback or a signal).

## Before any change: four questions

Answer them in your reply before editing. If one has no clear answer, stop and ask the user.

1. **Scope:** adding or changing → which product pillar does it serve? ([product-scope.md](../../rules/product-scope.md));
   removing → what stops working, and who still uses it?
2. **Job:** what is the one sentence of the new or changed part? If it needs "and", it is two parts.
3. **Home:** who uses it?
   - exactly one class → it is a **part** of that class's owner node;
   - several classes that are variants of one thing (used through one type, or sharing code) → a **member** of their family;
   - several unrelated classes on the same level → the level's **foundation**;
   - several levels → the lowest level that all of them reach.
4. **Uses:** what does it use? Every item must be below it (rule 4 above). A sibling in the list means the home is wrong
   or the owner must wire the two (see [recipes.md](references/recipes.md#change)).

## Doing it

- **Add** a part, a member, a family or an owner: [recipes.md#add](references/recipes.md#add).
- **Change** a part so it needs something new: [recipes.md#change](references/recipes.md#change).
- **Remove** a part: [recipes.md#remove](references/recipes.md#remove). Never remove what still has users.
- **Move** a part to its right home: [recipes.md#move](references/recipes.md#move). Moves are commits of their own.

## Finish

- **Test what changed:** a new leaf or part gets its own test; a changed leaf gets a new case in its test.
- **One rule, one owner:** when you move a shared rule down, every place that had its own copy now calls the one
  owner (delete the copies). A number shown in two places comes from one function.
- **The map:** after adding, moving or removing a part, run `python3 scripts/component_tree.py` and paste its output
  into section 3 of [components.md](../../../docs/architecture/components.md).

## Verify

```sh
python3 scripts/check_architecture.py          # cycles, member homes, layer rules
python3 scripts/component_tree.py              # the tree; every leaf must print its job
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && python3 scripts/affected_tests.py --run'
```

Build with `-j4` (an unbounded `-j` runs out of memory). The full suite before finishing:
`docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -j2 --output-on-failure'`.

## The tree today (read before judging existing code)

The rules above are the target. The repository is moving there node by node:
- Most nodes are still plain folders (`gps_node`, no code). They are **waiting to become an owner or a family**; do not
  convert one unless the task is about it. A **new** node is always an owner or a family.
- Some leaves of a plain folder still use an earlier sibling (legacy, listed in `scripts/architecture_siblings.txt`, which only shrinks: a new one fails `check_architecture.py`;
  where each goes is the [module guide](../../../docs/architecture/module-guide.md)). Do not add a new
  sibling use; do not copy the pattern.
- `gps_component(... PARTS ...)` and `gps_family(...)` enforce the rules physically: a part's or member's header is
  not on anyone else's include path, so a wrong include does not compile.
- Tests are still programs per level (`<level>/tests/`); a new leaf gets its own small test there (see recipes).

## Never

- Never add a base class or interface that only one class implements and no test fakes ("speculative generality").
- Never put two jobs in one leaf to avoid a new folder, and never split one job over two leaves.
- Never mix `git mv` with code edits in one commit; never add `Co-Authored-By` lines.
