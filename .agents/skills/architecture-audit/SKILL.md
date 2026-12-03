---
name: architecture-audit
description: Audits physical module tree, acyclic uses DAG, Protocol Class invariants, and Qt/GStreamer boundaries across GstPipeStudio. Use when refactoring modules, reviewing PRs, or diagnosing architecture check failures.
---

# Architecture Audit

Run the mechanical architecture and governance fitness checks to verify zero cycles, zero folder-ancestor uses, and clean Qt/GStreamer boundaries.

## Steps
1. Run the architecture fitness check and inspect computed levels:
   ```sh
   python3 scripts/check_architecture.py
   python3 scripts/check_architecture.py --levels | head -n 20
   ```
2. Run the AIDD governance check:
   ```sh
   python3 scripts/check_agents_governance.py
   ```
3. If `check_architecture.py` reports a violation:
   - **Cycle or Folder-Ancestor Use:** Break the cycle or invert the upward dependency (narrow interface, callback, or Qt signal), or move the shared piece to a lower module.
   - **Qt / GStreamer Boundary Leak:** Keep modules reachable from the Qt-free engine programs (`pipeline/`, `gstreamer/`, `sdk/`) free of Qt headers/targets, and keep `<gst/...>` inside `gstreamer/` and `sdk/`.
   - **Protocol Class Violation:** Split interfaces with `> 8` pure virtual methods into focused Capability Protocol Classes, and remove any non-static data members or missing virtual destructors.
   - **Shared App-State Violation:** Keep `QSettings`, `QStandardPaths`, and environment reads out of shared modules; read them at the process owner and pass values down.
   - **Baseline Drift:** Any resolved violation in `scripts/architecture_violations.txt` must be struck off; never add new violations to the baseline.
4. Re-run `ctest -L governance --output-on-failure` inside `build-docker-deepstream` to confirm green status.
