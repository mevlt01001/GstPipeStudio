---
name: parnas-architecture
description: Applies David Parnas's information-hiding, A-7E secret taxonomy, uses-relation, program-family, and anti-aging methodology to decompose and evaluate software modules. Use when designing new subsystems, evaluating modular boundaries, or planning structural refactoring.
---

# Parnas Architecture

Apply David Parnas's modularization theory (1972–1994) when deciding **what belongs inside a module** and **how to judge structural health**.

For this repository's folders, `DEPS` and checks, follow [modules](../modules/SKILL.md).

1. **Decompose by secret, not by flowchart.** A module hides one design decision that is likely to change, never a step of the execution.
2. **Name the kind of secret:** hardware or platform, behaviour the requirements ask for, or a decision of the software alone.
3. **`uses` is not `calls`.** *A* uses *B* when *A* is only correct if *B* is. The graph of it has no cycle.
4. **Subsets and extensions:** taking a feature away touches only the modules that hide it.
5. **The documents read as if the design had been rational,** and are kept true.
6. **Software ages** when it does not move with its users, and when it is changed by someone who does not know its structure.

The papers behind each: [principles](references/principles.md). To judge a module: [questions](references/refactoring-playbook.md).
