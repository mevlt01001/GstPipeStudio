# `src/engine` — Native GStreamer Engine

- **Lakos Levels 2–3:** Zero Qt (`QtCore`, `QtGui`, `QtWidgets` are forbidden).
- **Contracts (`contracts/`):** `gps_engine_contracts` `INTERFACE` target — zero `<gst/...>` headers.
- **Submodules (`gstwrapper/`, `session/`, `inspector/`, `importer/`, `telemetry/`):** Implement contracts using GStreamer. Siblings include only `contracts/` and `src/pipeline`, never sibling internals.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L engine --output-on-failure'
  ```
