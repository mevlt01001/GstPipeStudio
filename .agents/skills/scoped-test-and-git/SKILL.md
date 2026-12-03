---
name: scoped-test-and-git
description: Runs label-scoped CTests for fast module feedback and enforces history-preserving git mv and plain commit messages. Use when testing individual modules or preparing commits that move or refactor files.
---

# Scoped Testing & Git Traceability

## 1. Label-scoped CTest loop

The tests a change reaches, then the labels by level, then the full suite before finishing:
```sh
docker/dev.sh deepstream 'cmake --build build-docker-deepstream -j4 && python3 scripts/affected_tests.py --run'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L <label> --output-on-failure'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -j4 --output-on-failure'
```

Labels: `governance` (architecture and agent checks), `core`, `unit` (`pipeline/`), `engine` (`gstreamer/`),
`application` (`studio/`), `gui` (`gui/`), `cli`, `plugin`, `deepstream`, `sweep`, `slow`. Build with `-j4`.

## 2. Git rules

- **Moves alone:** never combine `git mv` with code edits in one commit. Commit the move first, record its SHA in
  `.git-blame-ignore-revs`, then commit the code change.
- **Messages:** `<area>: <one plain sentence of what is now true>`, e.g. `explorer: renaming in place is a leaf of
  its own`. No `Co-Authored-By` or tool trailers.
- **Check renames** before committing a move: `git diff --cached -M --stat` shows `R95`–`R100`.
