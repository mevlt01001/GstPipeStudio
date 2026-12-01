---
name: scoped-test-and-git
description: Runs label-scoped CTests for fast module feedback and enforces history-preserving git mv and module-scoped commits. Use when testing individual modules or preparing commits that move or refactor files.
---

# Scoped Testing & Git Traceability

## 1. Fast Label-Scoped CTest Loop
Run only the affected module tests during iteration, then run the full suite before finishing:
```sh
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L governance --output-on-failure'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L core --output-on-failure'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L unit --output-on-failure'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L engine --output-on-failure'
docker/dev.sh deepstream 'cd build-docker-deepstream && ctest -L application --output-on-failure'
```

## 2. History-Preserving Git Rules
- **Two-Step Rule:** Never combine `git mv` file relocations with code refactors in the same commit. Commit pure moves first (`chore(tree): ...`), record the SHA in `.git-blame-ignore-revs`, and then commit logic changes separately.
- **Module-Scoped Commit Messages:** Prefix commits with the module path (e.g., `feat(app/mcp): ...`, `refactor(engine/gstwrapper): ...`, `test(pipeline): ...`).
- **Verify Rename Detection:** Run `git diff --cached -M --stat` before committing moves to confirm Git tracks `R95–R100` renames.
