---
name: build-and-test
description: Builds GstPipeStudio, runs the tests a change reaches and then all of them, checks the style, and commits. Use when code, a test, a script or a page of the documentation was changed, and before a commit.
---

# Build and test

## While working

```sh
cmake --build build -j4 && ctest --test-dir build -L <module> --output-on-failure
scripts/lint.sh
```

`build` is this computer's build; without Qt it has everything but the window. The window builds in Docker:

```sh
docker/dev.sh ubuntu 'cmake -S . -B build-docker-ubuntu -G Ninja -DGPS_REQUIRE_QT=ON && cmake --build build-docker-ubuntu -j4'
docker/dev.sh ubuntu 'ctest --test-dir build-docker-ubuntu -L ui.canvas --output-on-failure'
```

A window test draws nothing on your screen (`QT_QPA_PLATFORM=offscreen`). `GPS_SHOTS=<folder>` makes the tests that know it save pictures: look at
them after a change to what the user sees.

## Before a commit

The commands of [AGENTS.md](../../../AGENTS.md), section 3, all of them. Never more than `-j4`: a compiler takes up to 1.5 GB of memory.

## The commit

- `<area>: <what is now true>`, one plain sentence.
- File moves alone: `git diff --cached -M --stat` shows only renames. Then `.git-blame-ignore-revs` gets the commit.
- No tool or AI trailers.
