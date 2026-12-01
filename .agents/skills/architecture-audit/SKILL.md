---
name: architecture-audit
description: Audits physical #include DAG boundaries, Lakos Protocol Class invariants, scope allowlists, and CMake target layering across GstPipeStudio. Use when refactoring modules, reviewing PRs, or diagnosing architecture.check failures.
---

# Architecture Audit

Run the mechanical architecture and governance fitness checks to verify zero layer leaks or protocol bloat.

## Steps
1. Run the architecture fitness check:
   ```sh
   python3 scripts/check_architecture.py
   ```
2. Run the AIDD governance check:
   ```sh
   python3 scripts/check_agents_governance.py
   ```
3. If `check_architecture.py` reports a violation:
   - **DAG Violation:** Extract an abstract Protocol Class into the lower layer's `contracts/` directory and invert the dependency (Dependency Inversion).
   - **Protocol Class Violation:** Split interfaces with `> 8` pure virtual methods into focused Capability Protocol Classes, and remove any non-static data members or missing virtual destructors.
   - **Scope Allowlist Violation:** Move unauthorized top-level directories out of `src/` or `apps/` (e.g., into `examples/`).
4. Re-run `ctest -L governance --output-on-failure` inside `build-docker-deepstream` to confirm green status.
