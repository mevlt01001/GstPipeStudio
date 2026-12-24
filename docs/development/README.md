# Working on GstPipeStudio

- [Architecture](architecture.md): how the program is cut into modules, and how a pipeline gets from a file to the screen.
- [Module guide](modules.md): every module, its job and what it hides.
- [Style](style.md): the C++ and the comments, and the tools that check them.

## Build and test

A C++20 compiler (GCC 11 or newer), CMake 3.16, Python 3 and GStreamer 1.20 with its development files are needed:

```sh
sudo apt install build-essential cmake pkg-config python3 libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-tools
cmake -S . -B build
cmake --build build -j4
ctest --test-dir build -j4 --output-on-failure
```

This builds every command line program into `build/bin`. The window also needs Qt 6.5 or newer, which Ubuntu 22.04 and
24.04 do not have. `scripts/setup/qt.sh` builds Qt 6.8 from its source into `~/Qt`; then name it:

```sh
scripts/setup/qt.sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="$HOME/Qt/6.8.3"
cmake --build build -j4
build/bin/gstpipestudio
```

Each compiler takes up to 1.5 GB of memory: `-j4` fits a computer with 8 GB.

A module's own tests: `ctest --test-dir build -L doc.session`. The tests start the real programs and play real pipelines
with GStreamer's test sources. They never read or write your own elements, templates or projects.

## The same in Docker

`docker/dev.sh` runs a command in an image that has everything, the lint tools included, as your own user:

```sh
docker/dev.sh ubuntu                          # configure, build and test in build-docker-ubuntu/
docker/dev.sh ubuntu 'scripts/lint.sh --all'  # any command
docker/dev.sh deepstream                      # on NVIDIA's DeepStream image, with your GPU
```

## Before a commit

| Command | What it checks |
|---|---|
| `scripts/lint.sh` | The files you changed: format, clang-tidy, which module includes what. `--all`: every file. |
| `scripts/check_uses.py` | The modules: names, levels, no cycle, each file's first lines. `--levels` prints who uses whom. |
| `scripts/module_guide.py` | Writes the [module guide](modules.md) anew. |
| `scripts/diagrams.sh` | Draws `docs/diagrams/` anew from the code. |

The lint tools (`clang-tidy`, `clang-format`, `clang-uml`) are installed by `scripts/setup/lint_tools.sh`. CI runs all
of these.

## Make a package

```sh
CMAKE_PREFIX_PATH="$HOME/Qt/6.8.3" scripts/make_deb.sh    # build-deb/GstPipeStudio-<ubuntu>-<arch>.deb
```

The package is for the Ubuntu it is made on.

## Where things are

| Folder | What is in it |
|---|---|
| `src/` | The program. A folder is a module, its tests are beside it in `tests/`. |
| `src/programs/` | One folder for each program: `gstpipestudio` (the window), `gps-check`, `gps-run`… |
| `sdk/element/` | The C++ library custom elements are written with. It knows nothing of the program. |
| `sdk/runtime/` | The C and C++ library that loads an exported pipeline in your own program. |
| `examples/` | Pipelines to open and learn from. |
| `docs/guide/` | The user's guide; the website is made from it. |
| `site/` | The website. |
| `agent_plugin/` | What an AI client is told about the program. |
| `packaging/`, `docker/`, `scripts/` | The package, the images, the tools of this page. |

## Environment variables

| Variable | What it does |
|---|---|
| `GPS_USER_DIR` | One folder for everything the programs keep, instead of your own folders. |
| `GPS_TEMPLATE_PATH` | More folders with templates, separated by `:`. |
| `GPS_PIPELINE_PATH` | Folders whose `.conf` files become GStreamer elements (`gst-launch-1.0` knows them too). |
| `GPS_MCP_AUDIT_DIR` | Where the record of what AI clients asked is written. |
| `GPS_ELEMENT_SDK_DIR`, `GPS_PACKAGE_KIT_DIR`, `GPS_AGENT_PLUGIN_DIR` | Where a program finds what it is installed with, when that is not beside it. |
