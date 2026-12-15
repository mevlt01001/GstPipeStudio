# GstPipeStudio v3

Built from scratch by Parnas' criteria: one module = one secret. The design is `docs/v3/module-guide.md`; each step has
its own document (`docs/v3/step1-engine-core.md`, `docs/v3/step2-isolation-validation.md`, `docs/v3/step3-metrics-import.md`). v3 builds apart from v2 while it grows.

```sh
cmake -S v3 -B build-v3 && cmake --build build-v3 -j4 && (cd build-v3 && ctest -j4 --output-on-failure)
python3 v3/scripts/check_uses.py v3 --levels   # the uses structure, also run by ctest
v3/scripts/lint.sh [--all] [--fix]              # Google style: clang-format, clang-tidy, the layering check
```

Rules: code lives only in leaf modules (`model/padkey`, `gst/pipeline`, ...); inner folders group them. A module
includes only its own headers, those of its `DEPS` and those of the libraries in its `LIBS`; clang checks it through
`<build>/modules.map`, which CMake writes from them (`cmake/module.cmake`; `-DGPS_LINT=ON` checks while building).
GStreamer stays inside `gst.*`. Gates (`gates/*`) wire modules and hold no rule. Style: `docs/v3/style-google.md`.

Step 1 (done): `gps-run plan.conf name=value` with v2's contract — v2's `tests/cli/cli_run_test.py` is its acceptance test.
Step 2a (done): `gps-update plan.conf` validates with temporary ends — v2's `tests/cli/cli_update_test.py` passes unchanged.
Step 2b (done): `gps-inspect version|list|element|plugin-file|compatible|caps` — v2's `tests/cli/cli_inspect_test.py` passes unchanged.
Step 2c (done): `gps-run` and `gps-update` open template references (`<conf folder>/templates/`, then `GPS_TEMPLATE_PATH`) — `gates/gps-run/tests/cli_template_test.py`.
Step 2d (done): `engine.supervisor` runs the engine in `gps-engine-worker` child processes; one contract test (`engine/api/tests/contract.h`) passes on both engines.
Step 2e (done): `build-v3/plugins/libgstgpsconf.so` makes every `.conf` in `GPS_PIPELINE_PATH` an element — v2's `tests/plugin/plugin_test.py` passes unchanged.
Step 3a (done): `gps-monitor plan.conf` prints a JSON sample every 250 ms — v2's `tests/cli/cli_monitor_test.py` passes unchanged.
Step 3b (done): `gps-import --output plan.conf "a ! b"` writes a gst-launch description as a `.conf` — v2's `tests/cli/cli_import_test.py` passes unchanged.
Step 4 (done): `gps-element` makes, builds, installs and imports custom elements — `docs/v3/step4-element-workshop.md`.
Step 5 (done): `gps-ship plan.conf name folder` makes a pipeline a shared library for other programs — `docs/v3/step5-packager.md`.
All programs land in `build-v3/bin/`.
