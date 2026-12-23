---
name: modules
description: Adds, changes, moves and removes modules of GstPipeStudio so that each hides one decision, has one home and uses only lower modules. Use before adding a feature, class or folder, before one module starts to use another, before moving or removing one, and when check_uses.py or the layering check of lint.sh fails.
---

# Modules

[Architecture](../../../docs/development/architecture.md) explains the two structures; the [module guide](../../../docs/development/modules.md)
lists every module. First answer the four questions of [AGENTS.md](../../../AGENTS.md), section 0.

## Add

1. Look for the decision's owner in the module guide. When one owns it already, the change goes there.
2. `src/<group>/<name>/` holds `<name>.h` (`// <name>.h – <job>.`, `// Secret: <what it hides>.`), `<name>.cc`, `tests/<name>_test.cc` and

   ```cmake
   gps_module(<group>.<name> SOURCES <name>.cc DEPS <the modules it uses>)
   gps_test(<group>.<name> <name>_test tests/<name>_test.cc)
   ```

3. Name the folder in `src/CMakeLists.txt`, after the modules it uses.
4. Give a command line program its use, then the window. Then `python3 scripts/module_guide.py`.

## Change what a module uses

- `b` is lower: add it to `a`'s `DEPS` and include its header.
- `b` is higher, or a cycle appears: the shared part becomes a module below both, or the program that wires them gives `a` a function.
- Two window parts that must follow each other are wired by the one that holds both, with a signal.

## Remove

`grep -rn "<group>.<name>" src --include=CMakeLists.txt` lists its users. Users left: stop and tell who they are. None left: the folder, its line in
`src/CMakeLists.txt`, then the module guide.

## Move

`git mv` alone in a commit. The dotted name, the include paths and the include guards follow in the next one.

## Check

```sh
python3 scripts/check_uses.py && python3 scripts/check_uses.py --levels | head -30
scripts/lint.sh
```
