# sdk: what users write against

- `sdk/element` (C++17) is the library custom elements are written with. `sdk/runtime` (C99 and C++17) loads an exported
  pipeline in a user's own program.
- **Alone:** no header of `src/`, no Qt. Each builds and tests by itself: `cmake -S sdk/element -B /tmp/sdk && cmake --build
  /tmp/sdk -j4 && ctest --test-dir /tmp/sdk --output-on-failure`.
- **A promise:** elements and programs users have compiled against these headers must keep compiling, and an exported library
  must keep loading (`abi.h` is versioned; nothing in it is changed, only added at the end).
- Style: four spaces, `camelCase` functions (`sdk/.clang-format`).
