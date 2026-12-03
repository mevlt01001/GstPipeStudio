# `sdk` — Standalone C++17 ElementSDK & RuntimeSDK

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 (component-tree skill).
- **Lakos Level 1 (Standalone):** Zero Qt and zero headers of `core`/`pipeline`/`engine`/`app`/`gui`. Must remain independently buildable via `cmake -S sdk/element` and `cmake -S sdk/runtime`.
- **Install paths preserved:** `sdk/element` installs to `lib/gstpipestudio/sdk`; `sdk/runtime` installs to `lib/gstpipestudio/runtime_sdk`.
- **Scoped tests:**
  ```sh
  docker/dev.sh deepstream 'cmake -S sdk/element -B /tmp/sdk-e -G Ninja && cmake --build /tmp/sdk-e && ctest --test-dir /tmp/sdk-e --output-on-failure'
  ```
