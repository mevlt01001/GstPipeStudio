# GstPipeStudio: rules for whoever changes it

Read [architecture](docs/development/architecture.md) and [style](docs/development/style.md) before changing code, and find the
module in the [module guide](docs/development/modules.md).

## 0. Before you add, change, move or remove anything

Answer these four questions in your reply first:

1. **Scope:** which product pillar does it serve ([product scope](.agents/rules/product-scope.md))? When something goes away:
   what stops working, and who still uses it?
2. **Job:** the one sentence of its header's first line (`// name.h – <job>.`). A sentence that needs "and" is two modules.
3. **Home** ("what is part of what"): the folder follows what a module belongs to, never who uses it. What decision does it
   hide (`Secret:`)?
4. **Uses** ("who needs whom"): its `DEPS`. No cycle; a module uses only modules of a lower level.

A rule has one owner, and every place that showed it calls that owner. New or changed behaviour gets a test. **A request to
remove something that still has users, or a vague one ("seems unneeded"), is answered with the users and a question, not with a
deletion.**

## 1. The two structures

1. **One module = one folder of `src/`, one CMake target, one job, one secret.** Only leaves hold code.
2. **The module structure is a tree** (folders), **the uses structure is a graph without a cycle** (`DEPS`). They are not the
   same thing, and neither follows from the other.
3. **Boundaries:** GStreamer only in `gst.*`. Qt only in `qtui`, `ui.*` and `programs/gstpipestudio`. The environment and the
   user's folders are read only by programs, which pass them down.
4. **The window holds no rule.** What it can do, a command line program can do too, over the same module.
5. **`sdk/` stands alone:** no header of `src/`, no Qt ([its rules](sdk/AGENTS.md)).
6. An interface exists only when a second implementation, a test's fake or an inverted dependency needs it.

## 2. What must hold

- **Files users have:** a `.conf`, a `.gpsproj`, a custom element or an exported library made by an earlier version still
  opens. A command's JSON keys and exit codes do not change without a reason a user would accept.
- **A user's file is never written by a check, an import or an open.**
- **GStreamer is measured, not remembered:** a claim about its behaviour comes from a test or a run on this computer.
- **Words:** what a user reads is short, plain English and says what to do next. No jargon without its meaning.

## 3. Verification

```sh
cmake -S . -B build && cmake --build build -j4 && ctest --test-dir build -j4 --output-on-failure   # without Qt too
docker/dev.sh ubuntu 'cmake -S . -B build-docker-ubuntu -G Ninja -DGPS_REQUIRE_QT=ON && cmake --build build-docker-ubuntu -j4 \
  && ctest --test-dir build-docker-ubuntu -j4 --output-on-failure && GPS_BUILD=build-docker-ubuntu scripts/lint.sh --all'
python3 scripts/check_uses.py && python3 scripts/module_guide.py && python3 scripts/check_agents_governance.py
```

Always `-j4`. `scripts/diagrams.sh` and `scripts/module_guide.py` write files that belong in the same commit as the change that
moved them. A module's tests alone: `ctest --test-dir build -L <module>`.

## 4. Commits

`<area>: <what is now true>`. File moves (`git mv`) are commits of their own, without edits. No tool or AI trailers.
