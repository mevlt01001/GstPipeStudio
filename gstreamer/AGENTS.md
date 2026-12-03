# `gstreamer` — GStreamer in this process

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow the module rule
  (`docs/architecture/modules.md`): a module uses its own code, its direct children's faces and libraries.
- **No Qt.** A child of the root; the engine programs and the `gstgpsconf` plugin are made of it.
- **Face:** `gstreamer.h`, the only header the root's gates include.
- **Own code:** `session` (a Graph checked or played once) and `gst_engine` (the backend of gps-update).
- **Children:** `inspect/` (the registry's answers), `import/` (a launch text read in), `build/` (a Graph built into a
  GstBin; its private child `element/` makes one element), `telemetry/` (private: live samples of a run).
- **Libraries it uses:** the product's language in `lib/` and `lib/gstterms` (GStreamer's objects in its terms).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L engine --output-on-failure'
  ```
