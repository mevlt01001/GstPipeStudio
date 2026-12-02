# Recipes

Target names follow the folder path: `gui/document/tabs/` → `gps_gui_document_tabs`; a part `close/` of it →
`gps_gui_document_tabs_close`; a family's base → `<family target>_base`. Headers are included by file name only
(`#include "tabs.h"`), so a move never edits an `#include`.

## Add

### A part of an existing class

The class is a leaf `X` and needs a new part `p` that nobody else uses:
1. `X/p/p.h` (first line `// p.h – <job>.`), `X/p/p.cpp`, `X/p/CMakeLists.txt`:
   `gps_component(<X target>_p [QT] DEPS <only what p uses>)`.
2. In `X/CMakeLists.txt` add `PARTS p` to `gps_component(...)`. `X` is now an owner node; its own files stay where they
   are. Nobody but `X` can include `p.h`.
3. Test: `<level>/tests/p_test.cpp`, an executable that links only `<X target>_p` (not the whole level: the part's
   header is on no other include path); `add_test(NAME <level>.p_test ...)` with `LABELS <level>`, like the level's
   other tests (`gui.pipelinesummary_test`).

### A member of a family

1. `F/m/m.h`, `F/m/m.cpp` with `class M : public <Base>`; implement every pure virtual (the compiler refuses otherwise).
2. `F/m/CMakeLists.txt`: `gps_component(<F target>_m [QT] DEPS <F target>_base <what m uses>)`.
3. Add `m` to `MEMBERS` in `F/CMakeLists.txt`; register the member where the family is wired (the composition root or
   the family's registry).

### A new family

Only with evidence (shapes.md). Create `F/` with the base (`F/f.h`, its `.cpp` if it has code) and
`gps_family(<F target> [QT] DEPS <what the base uses> MEMBERS ...)`. Move the existing variants in as members
(see Move), one commit of moves, then one of code.

### A new owner node or foundation leaf

A new feature that is a whole of its own becomes an owner node under the level (or owner) whose job it serves; a leaf
that several owners of a level share goes to that level's foundation. Add the folder to the parent's
`CMakeLists.txt` (`add_subdirectory` + the parent's child list).

## Change

A part `a` now needs something from `b`:
- `b` is below `a` (its part, its base, the foundation, a lower level) → add `b`'s target to `a`'s `DEPS`. Done.
- `b` is a **sibling** of `a` → do not include `b`. Choose:
  1. **Owner wires them:** `a` declares what it needs (a small interface in `a.h`, a `std::function`, or it connects to
     a signal); the owner creates both and passes `b` in. `a` never knows `b`.
  2. **It is shared:** what `a` needs of `b` is used by several → move that piece down to the foundation, and make
     `b` use it too (delete `b`'s own copy), so both show the same thing because it is one thing.
  3. **It is really a part:** `a` is the only user of `b` → move `b` under `a` as its part.
- `b` is **above** `a` (`a`'s owner or a higher level) → invert: `a` defines the interface, `b` implements it.

Whatever you choose, add a test case for the new behaviour to the changed leaf's test.

## Remove

1. Find every user, both ways:
   `grep -rn "<target>" --include=CMakeLists.txt .` and `grep -rn '#include "<name>.h"' core pipeline engine app gui apps sdk`.
2. Users left → stop and report them; remove a part only after its users no longer need it.
3. No users → delete the folder, its line in the parent's `PARTS` / `MEMBERS` / child list, its test and its
   registration; then run the checks and the affected tests.

## Move

1. `git mv` the folder; edit only `CMakeLists.txt` files (target names follow the path). Commit the move alone.
2. Then fix what the move uncovered (a `DEPS` list, a wiring) in a separate commit.
3. `python3 scripts/check_architecture.py`, build, `python3 scripts/affected_tests.py --run`.
