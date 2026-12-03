# Recipes

Target names follow the folder path: `gui/document/tabs/` → `gps_gui_document_tabs`; a family's base → `<target>_base`.
Headers are included by file name only (`#include "tabs.h"`), so moving a folder does not edit `#include`s.

## Add

### A child module (part of an owner)
1. `X/p/p.h` (first line `// p.h – <job>.`), `X/p/p.cpp`, `X/p/CMakeLists.txt`:
   `gps_component(<X target>_p [QT] DEPS <lower modules p uses>)`.
2. In `X/CMakeLists.txt`, add `PARTS p` to `gps_component(...)` (or `add_subdirectory(p)` + `DEPS <X target>_p`).
3. Test: `<top>/tests/p_test.cpp` linking `<X target>_p`; register with `add_test` and `LABELS`.

### A polymorphic variant
1. `F/m/m.h`, `F/m/m.cpp` with `class M : public <Base>`; implement every pure virtual.
2. `F/m/CMakeLists.txt`: `gps_component(<F target>_m [QT] DEPS <F target>_base <what m uses>)`.
3. Add `m` to `MEMBERS` in `F/CMakeLists.txt` (or `DEPS` where wired), and register it at the owner / composition root.

### A new module
Choose the folder by **"what is part of what"** (never by who uses it). Add `CMakeLists.txt` with `gps_component(...)`
and register `add_subdirectory(...)` in its parent folder's `CMakeLists.txt`.

## Change

A module `a` needs something from `b`:
- `b` is **not** a folder ancestor of `a`, creates **no cycle**, and respects Qt/GStreamer rules → add `b`'s target to
  `a`'s `DEPS` and `#include` `b`'s header. Verify with `python3 scripts/check_architecture.py --levels`.
- `a` and `b` are **siblings that must cooperate at runtime** → let their owner wire them (interface, `std::function`,
  or Qt signal) instead of coupling them directly when they represent independent parts.
- `b` is a **folder ancestor** of `a` (or using `b` creates a cycle) → invert the dependency (`a` defines a narrow
  interface or callback; `b` or the owner implements/wires it) or extract the shared part into a lower module.

Add a test case for any new or changed behaviour.

## Remove

1. Find every user, both ways:
   `grep -rn "<target>" --include=CMakeLists.txt .` and `grep -rn '#include "<name>.h"' pipeline vocabulary gstreamer studio gui sdk *.h *.cpp`.
2. Users left → stop and report them to the user; remove a module only after its users no longer need it.
3. No users → delete the folder, its line in the parent's `CMakeLists.txt`, its test, and its registration; run checks.

## Move

1. `git mv` the folder to its proper "part of" home; edit only `CMakeLists.txt` target/subdirectory names. Commit the
   pure move alone.
2. Fix any `DEPS`, wiring, or `scripts/architecture_violations.txt` entries in a separate commit.
3. Run `python3 scripts/check_architecture.py`, build (`-j4`), and run `scripts/affected_tests.py --run`.
