# `gui` — Qt6 Widgets Presentation Layer

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Boundaries:** Qt6 Widgets + `studio/` + `vocabulary/` + `pipeline/`. Zero `<gst/...>` includes.
- **Layout:** folder tree by "what is part of what" (`base/`, `chrome/`, `tabclose/`, `dialogs/`, `notifications/`, `explorer/`, `document/`); uses declared in `DEPS` stay acyclic and never point to a folder ancestor.
- **UI Invariants:** All user-visible strings must remain strictly in English (`ux_test` enforces this). Keep `Theme` palette contrast ratios (`>= 4.5:1` text, `>= 3.0:1` accent/focus).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L gui --output-on-failure'
  ```
