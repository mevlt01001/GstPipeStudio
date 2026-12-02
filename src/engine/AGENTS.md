# `src/engine` — Native GStreamer Engine

- **Lakos Levels 2–3:** Zero Qt (`QtCore`, `QtGui`, `QtWidgets` are forbidden).
- **Contracts (`contracts/`):** `gps_engine_contracts` `INTERFACE` target — zero `<gst/...>` headers.
- **Components (`gst/`, `inspector/`, `builder/`, `run/`, `gst_engine/`, `importer/`):** Implement contracts using GStreamer. Each uses only components before it in that order, `contracts/` and `src/pipeline` (`docs/architecture/components.md`).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L engine --output-on-failure'
  ```
