# `gstreamer` — GStreamer in this process

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Qt-free:** used by the Qt-free engine programs (`gps-inspect`, `gps-update`, `gps-run`, `gps-import`, `gps-monitor`) and the `gstgpsconf` plugin. Never link or include Qt.
- **Face:** `gstreamer.h`, `session.h`, `gst_engine.h` (native session, validation, playback, and execution backend).
- **Child modules:** `terms/` (GStreamer types in `pipeline` terms), `inspect/` (registry inspection), `import/` (launch text parsing), `build/` (builds a `Graph` into a `GstBin`, with `element/`), `telemetry/` (live run pad samples).
- **Uses:** `pipeline/*` modules declared in `DEPS` (downward, acyclic).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L engine --output-on-failure'
  ```
