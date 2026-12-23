# Style

The C++ of `src/` follows the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html). A tool owns each
rule; what no tool checks is for the reviewer.

| Rule | Who checks it |
|---|---|
| C++20, no exceptions | the compiler (`cmake/module.cmake`) |
| Two spaces, 80 columns | `src/.clang-format` |
| Names, direct includes, fixed-width integers, `override`, no `using namespace` | `src/.clang-tidy`: every finding is an error |
| A module includes only the headers of its `DEPS` and `LIBS` | clang's layering check, from the module map CMake writes |
| File names, the first lines of a file, include guards, levels, GStreamer only in `gst.*`, Qt only in the window | `scripts/check_uses.py` |

`scripts/lint.sh` runs all of them on the files you changed. `cmake -DGPS_LINT=ON` runs them while it builds.

## Names

Types and functions are `PascalCase`, variables `snake_case`, a class's members end in `_`, constants and enumerators are
`kName`, macros begin with `GPS_`. An accessor and a `set_` function are `snake_case`; clang-tidy cannot tell an accessor, so
`src/.clang-tidy` lists them by name.

What other programs rely on keeps its own names: the command line, JSON keys, `.conf` files, the tools an AI client calls, and
the faces of `sdk/`.

`sdk/` is what users write against: C++17, four spaces, `camelCase` functions (`sdk/.clang-format`).

## Comments

A file begins with its job and, when it hides something, what it hides:

```cpp
// versions.h – the earlier versions of a file, kept beside it: what a save
// went over.
// Secret: where they are kept, how a version is named, how many are kept.
// SPDX-License-Identifier: MIT
```

A job that needs an "and" is two modules. Below that, a comment says what the code cannot: a constraint, a reason, what
happens at the edge. Words are short and plain; the same goes for every text a user reads.

## Tests

A test stands beside what it tests, in `tests/`. New or changed behaviour gets one. A C++ test uses `testing/check.h`; a test of
a program is a Python script that starts it (`gps_script_test`). A test reads what a user would see: an answer, a file, the
pixels of a picture.

## Commits

`<area>: <what is now true>`, for example `engine: a check waits for the input only once the elements have started`. Moves
of files are commits of their own, without edits.
