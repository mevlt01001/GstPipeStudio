# `gui` — Qt6 Widgets Presentation Layer

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 (component-tree skill).
- **Lakos Level 6:** Depends on `app` and Qt6 Widgets. Zero direct `<gst/...>` includes.
- **Layout:** one folder per component under its node (`style`, `controls`, `canvas`, `frames`, `pages`, `panes`, `dialogs`, `explorer`, `chrome`, `document`, `window`); dependencies only go down (root `AGENTS.md` section 0).
- **UI Invariants:** All user-visible strings must remain strictly in English (`ux_test` enforces this). Keep `Theme` palette contrast ratios (`>= 4.5:1` text, `>= 3.0:1` accent/focus).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L gui --output-on-failure'
  ```
