---
name: parnas-architecture
description: Applies David Parnas's information-hiding, A-7E secret taxonomy, uses-relation, program-family, and anti-aging methodology to decompose and evaluate software modules. Use when designing new subsystems, evaluating modular boundaries, or planning structural refactoring.
---

# Parnas Architecture

Apply David Parnas's modularization theory (1972–1994) when deciding **what belongs inside a module** and **how to judge structural health**.

For repository-specific folder placement, CMake `DEPS`, and verification commands, follow [component-tree](../component-tree/SKILL.md) and [architecture-audit](../architecture-audit/SKILL.md) rather than duplicating those rules here.

## Parnas Principles (with Source Papers)

1. **Decomposition by Secret, Not Flowchart (Parnas, 1972 — *Criteria To Be Used in Decomposing Systems into Modules*):**
   - Decompose a system around *design decisions that are likely to change* (a data representation, an external device/API quirk, a file format, a policy), never around execution steps ("step 1, step 2").
   - Every module hides one secret behind an interface that reveals nothing about how that secret is implemented.
2. **A-7E Three-Axis Secret Taxonomy (Parnas, Clements & Weiss, 1985 — *The Modular Structure of Complex Systems*):**
   - **Hardware / Platform-Hiding:** Secrets about physical devices, OS/POSIX facilities, or third-party runtimes.
   - **Behavior-Hiding:** Secrets derived directly from external requirements—what the user sees and commands.
   - **Software-Decision:** Internal algorithms, representations, and heuristics chosen by developers, independent of hardware or external requirements.
   - See [principles.md](references/principles.md) for the full paper-to-principle mapping.
3. **Precise Definition of `uses` vs `calls` (Parnas, 1974; 1979):**
   - Program *A* **uses** program *B* if and only if *A* requires the presence of a correct implementation of *B* to satisfy *A*'s own specification.
   - `uses` is not synonymous with `calls`: *A* can call *B* without using it (e.g., an optional error callback), and *A* can use *B* without calling it (e.g., relying on *B* to populate shared state or initialize a resource).
4. **Program Families, Extension, and Contraction (Parnas, 1976; 1979):**
   - Design a common core plus minimal increments so useful subsets can be built and shipped without carrying unwanted features.
   - Contracting a feature should touch only the modules that hide that feature's secret, never core data models or unrelated layers.
5. **Module Guide & Faking a Rational Design Process (Parnas & Clements, 1986):**
   - Real design happens iteratively, but documentation—the Module Guide (tree of secrets) and Abstract Interfaces—must be kept current as if the system had been derived cleanly from requirements.
6. **Two Causes of Software Aging (Parnas, 1994):**
   - **Lack of movement:** Failing to adapt to changing user needs and environments.
   - **Ignorant surgery:** Making quick patches without understanding the original modular boundaries, causing structural decay and leaked secrets.

## Local Repository Conventions

Repo-specific enforcement rules live in their owning files—do not redefine them here:
- Folder placement, CMake `DEPS`/`PARTS`, `<= 8` pure virtuals (`I...` prefix), and Qt/GStreamer boundaries: [component-tree](../component-tree/SKILL.md) and [oop-architecture.md](../../rules/oop-architecture.md).
- Diagnostic playbook for evaluating changes: [refactoring-playbook.md](references/refactoring-playbook.md).
