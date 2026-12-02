# `src/gui` — Qt6 Widgets Presentation Layer

- **Lakos Level 6:** Depends on `src/app` and Qt6 Widgets. Zero direct `<gst/...>` includes.
- **Layout:** one folder per component under its node (`style`, `controls`, `canvas`, `frames`, `pages`, `panes`, `dialogs`, `explorer`, `chrome`, `document`, `window`); a node uses only the nodes before it.
- **UI Invariants:** All user-visible strings must remain strictly in English (`ux_test` enforces this). Keep `Theme` palette contrast ratios (`>= 4.5:1` text, `>= 3.0:1` accent/focus).
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L gui --output-on-failure'
  ```
