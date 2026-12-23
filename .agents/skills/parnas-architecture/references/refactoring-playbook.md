# Parnas Evaluation Checklist

Use this checklist when auditing existing modules or designing new subsystems.

## 1. Secret & Boundary Questions (1972 / 1985)

- **One secret:** Can the module's responsibility be stated in one sentence without "and"? Which A-7E category (Hardware-Hiding, Behavior-Hiding, Software-Decision) does it belong to?
- **No leaked secrets:** Does the header expose internal data structures, third-party platform headers, or implementation-specific types that force callers to recompile or know the secret?
- **No split secret:** Is one design decision (such as both reading and writing a format, or initializing and using a resource) split across two unrelated modules?

## 2. `uses` & Contraction Questions (1974 / 1979)

- **`uses` vs `calls`:** Does every dependency in `uses` reflect a real correctness requirement, or is a module pulling in siblings/ancestors unnecessarily?
- **Hidden order dependencies:** Does calling *A* silently require *B* to have been initialized or invoked first without declaring it in the type or interface?
- **Contraction test:** If a feature is removed or a minimal subset is built, how many unrelated modules must change?
- **Extension test:** Does adding a new variant require editing switch/if-chains across multiple files, or only adding a new variant module?

## 3. Anti-Aging Questions (1986 / 1994)

- **No ignorant surgery:** Are callers bypassing an interface via side-channel maps, `dynamic_cast`, or `mutable` state inside `const` queries?
- **Living documentation:** Is `docs/development/modules.md` what `scripts/module_guide.py` writes?
- **Contract verification:** Is each abstract interface's external promise tested the same way on all its implementations (`src/engine/api/tests/contract.h`)?
