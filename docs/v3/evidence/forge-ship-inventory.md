# GstPipeStudio Custom-Element & Pipeline Export Inventory

> **Layout note:** `examples/plugins` does not exist; `examples/` contains only `examples/monitoring/` (examples/monitoring/README.md:1). SDK examples live in `sdk/element/examples/` (sdk/element/CMakeLists.txt:108-121) and `sdk/runtime/examples/` (sdk/runtime/CMakeLists.txt:20-21), and AI client skills/rules live in `agent_plugin/gstpipestudio/` (agent_plugin/gstpipestudio/plugin.json:1-18).

---

## 1. Custom Element Specification & Disk Layout

### `PluginSpec` Model
Defined in studio/pluginspec/pluginspec.h:8-68 and studio/pluginspec/pluginspec.cpp:14-292:
- **Top-level fields** (pluginspec.h:44-60): `id` (must match `a-za-z0-9_*`, pluginspec.cpp:153-157), `longName`, `description`, `klass` (if blank, `category()` returns `"Source"`, `"Sink"`, or `"Filter"`, pluginspec.cpp:146-151), `author` (`"GstPipeStudio"`), `version` (`"0.1.0"`), `license` (`"LGPL"`), `archetype` (`PluginArchetype::Auto`), `ports` (defaults to `"sink"` + `"src"` `VideoRaw` `"RGBA"`), `properties`, `extraPkgConfig`, `extraFindPackages`, `coordination` (`Independent` | `AllReady` | `PtsWindow`), `toleranceMs` (`20`), `live` (`false`), `clockSync` (`false`), `uriProtocol` (`a-za-z0-9+.-*`, valid on `Source` only, pluginspec.cpp:208-209).
- **Archetypes** (pluginspec.h:8, pluginspec.cpp:131-144): `Auto`, `VideoFilter`, `AudioFilter`, `Transform`, `Source`, `Sink`, `GeneralElement`. `resolvedArchetype()` maps `Auto` to `GeneralElement` if any port is non-`Always`, non-`Direct`, or not named `"sink"`/`"src"`; to `Source`/`Sink` for 1 port; to `VideoFilter`/`AudioFilter` when both ports use `VideoRaw`/`AudioRaw`; else `Transform`. Non-`GeneralElement` archetypes reject non-standard port counts/names/modes, and `VideoFilter`/`AudioFilter` require `VideoRaw`/`AudioRaw` (pluginspec.cpp:186-199). Non-`Independent` coordination requires `GeneralElement` with at least two `Always` `BoundedQueue` sink ports (pluginspec.cpp:200-207).
- **Pads (`PluginPortSpec`)** (pluginspec.h:18-30, pluginspec.cpp:110-119,167-184): `name` (`a-zA-Za-zA-Z0-9_*`, plus optional `%u`/`%d` on `Request`), `direction` (`Sink` | `Src`), `presence` (`Always` | `Request` | `Sometimes`; `Sometimes` rejected on `Sink`, `Request` on `Sink` requires `Direct`), `capsPreset` (`VideoRaw` -> `video/x-raw`, `VideoNvmm` -> `video/x-raw(memory:NVMM)`, `AudioRaw` -> `audio/x-raw`, `ByteStream` -> `application/octet-stream`, `CustomMime` -> `capsDetail`, `Any` -> `ANY`), `capsDetail` (comma-prefixed fields or `format=(string){...}`), `inputMode` (`Direct` | `Mailbox` | `BoundedQueue`), `mailboxDefault`, `queueCapacity` (`8`), `overflowPolicy` (`Block` | `DropOldest` | `DropNewest`).
- **Properties (`PluginPropertySpec`)** (pluginspec.h:32-42, pluginspec.cpp:89-98,210-218): `name` (`a-zA-Za-zA-Z0-9_-*`, `"name"` and `"parent"` reserved, `_`/`-` deduplicated), `nick`, `blurb`, `type` (`Bool`->`bool`, `Int`->`int32_t`, `UInt`->`uint32_t`, `Int64`->`int64_t`, `UInt64`->`uint64_t`, `Float`->`float`, `Double`->`double`, `String`->`std::string`), `defaultValue`/`minValue`/`maxValue` (JSON keys `"default"`, `"min"`, `"max"`, pluginspec.cpp:234,279-281), `mutability` (`Null` | `Ready` | `Paused` | `Playing`), `controllable` (`bool`).

### Disk Layout
- **Plugins root (`pluginsDir`):** `<QStandardPaths::AppDataLocation>/plugins` by default, or `<GPS_USER_DIR>/plugins` when `GPS_USER_DIR` is set (processenv.h:24-33, studio/apppaths/apppaths.cpp:6-27). Application name is `"gstpipestudio-development"` on Development builds and `"gstpipestudio"` on Release builds (studio/buildinfo/buildinfo.h:20-22, main.cpp:76).
- **Per-plugin folder `<pluginsDir>/<id>/`** (studio/plugins/pluginlibrary.cpp:20-21,96-102,223-261):
  - `plugin.json`: serialized `PluginSpec` with `"schema": 1` (pluginspec.cpp:236,245), plus `"binaryOnly": true` and `"module": "libgst<name>.so"` for binary-imported plugins (pluginlibrary.cpp:246-253).
  - `<id>.cpp` & `CMakeLists.txt`: generated source and build file (absent when `binaryOnly`, pluginlibrary.cpp:98-102,274-277).
  - `.build-status.json`: SHA-256 `fingerprint` of all non-`build/` files, last `error`, and trailing 256 KiB of `output` (pluginlibrary.cpp:126-144,255-261).
  - `build/`: CMake build tree (studio/plugins/toolchain/plugintoolchain.cpp:67).
- **Published binaries:** `<pluginsDir>/.bin/libgst<id>.so` (studio/pluginpaths/pluginpaths.cpp:5-6, pluginlibrary.cpp:116,287).
- **Store / Library interfaces:** `PluginStore` (studio/pluginstore/pluginstore.h:31-44) is implemented by `PluginLibrary` (studio/plugins/pluginlibrary.h:27-70) and exposed to MCP tools `list_custom_plugins`, `scaffold_custom_plugin`, `update_custom_plugin_code`, `build_custom_plugin` (studio/agents/tools/plugins/plugin_tools.cpp:12-141).

---

## 2. Scaffolding, Building, Registry Visibility, Renaming & Removal

### Code Generation (`PluginScaffolder`)
- `PluginLibrary::createPlugin` stages files in `<pluginsDir>/.new-XXXXXX` and renames into `<pluginsDir>/<id>` (pluginlibrary.cpp:263-291).
- **`<id>.cpp`** (studio/plugins/scaffold/pluginscaffolder.cpp:379-418): defines `CustomElement final : public <Base>` in an anonymous namespace with:
  1. `// BEGIN GPS_PLUGIN_SPEC` ... `// END GPS_PLUGIN_SPEC` containing `pluginDescription`/`pluginVersion`/`pluginLicense`, `static void describe(ElementClassBuilder& b)` (metadata, `addSrcPort`/`addSinkPort`, `b.properties.prop(...)`, optional `enableUriHandler`), and archetype `configure()` / lifecycle setup (pluginscaffolder.cpp:54-220,409).
  2. Archetype-specific starter methods outside marker regions (pluginscaffolder.cpp:226-328,411).
  3. `// BEGIN GPS_PLUGIN_PROPERTIES` ... `// END GPS_PLUGIN_PROPERTIES` declaring `prop_<name>_` members (pluginscaffolder.cpp:36-51,412).
  4. `GPS_ELEM_DEFINE_PLUGIN(<id>, ...)` registering `<id>` via `registerElement<CustomElement>` (pluginscaffolder.cpp:413-417).
- **`CMakeLists.txt`** (pluginscaffolder.cpp:420-431): `cmake_minimum_required(VERSION 3.16)`, `find_package(GpsElementSdk CONFIG REQUIRED)`, `add_library(custom_plugin MODULE <id>.cpp)`, `OUTPUT_NAME gst<id>`, `cxx_std_17`, `-Wall -Wextra`, `-Wl,--no-undefined`, links `GpsElementSdk::Plugin`, plus `# BEGIN GPS_PLUGIN_DEPENDENCIES` ... `# END GPS_PLUGIN_DEPENDENCIES` (`find_package(<Name> REQUIRED)` linking `<Name>::<Name>` and `pkg_check_modules(PLUGIN_DEPS ...)` linking `PkgConfig::PLUGIN_DEPS`, pluginscaffolder.cpp:361-373).
- **Spec updates:** `updateSpec` rejects changing `id` or `resolvedArchetype()` and rewrites only the 3 marker regions, rolling back on write failure (pluginlibrary.cpp:301-328, pluginscaffolder.cpp:338-359,433-443).

### Toolchain & Build (`CMakePluginBuilder`)
- **Executable discovery** (processenv.h:51-57): `QStandardPaths::findExecutable` locates `cmake`, `pkg-config`, `c++`, and `ninja`.
- **SDK discovery** (plugintoolchain.cpp:161-169): checks `cmake/GpsElementSdkConfig.cmake` in (1) `GPS_ELEMENT_SDK_DIR` env var (processenv.h:57), (2) `<applicationDirPath>/../sdk`, (3) `GPS_ELEMENT_SDK_BUILD_DIR` (`${CMAKE_BINARY_DIR}/sdk`, CMakeLists.txt:34,96,113).
- **Build steps** (plugintoolchain.cpp:55-82): runs asynchronously with `LC_ALL=C`:
  1. `pkg-config --exists gstreamer-1.0 gstreamer-base-1.0 gstreamer-video-1.0 gstreamer-audio-1.0 gstreamer-allocators-1.0`
  2. `cmake -S <dir> -B <dir>/build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGpsElementSdk_DIR=<sdk>/cmake` (adds `-G Ninja` or `-G "Unix Makefiles"` when `CMakeCache.txt` does not exist)
  3. `cmake --build <dir>/build --parallel`
- Compiler diagnostics are parsed via `^(.+?):(\d+)(?::(\d+))?:\s+(fatal error|error|warning|note):\s+(.*)$` (plugintoolchain.cpp:146-157).

### Install & GStreamer Visibility
- **Isolated verification** (plugintoolchain.cpp:108-119,176-202): runs `gps-inspect plugin-file <dir>/build/libgst<id>.so` (gps-inspect.cpp:35-40, `gst_plugin_load_file` in gstreamer/inspect/inspector.cpp:94-111) with `GST_REGISTRY_1_0=<tempdir>/registry.bin`, `GST_PLUGIN_PATH_1_0=""`, `GST_PLUGIN_PATH=""`, and `LD_BIND_NOW=1`, checking that factory `<id>` is registered.
- **Publishing** (pluginlibrary.cpp:364-375, plugintoolchain.cpp:204-228): verifies SHA-256 `fingerprint` did not change mid-build, then atomically writes `<pluginsDir>/.bin/libgst<id>.so` via `QSaveFile`, advancing mtime by +1 second if `now <= previous` so GStreamer's whole-second registry check rescans it.
- **`GST_PLUGIN_PATH_1_0` & Catalog refresh:** `PluginPaths::searchPath` prepends `<pluginsDir>/.bin` (when `libgst*.so` exists) to inherited `GST_PLUGIN_PATH_1_0` / `GST_PLUGIN_PATH` (pluginpaths.cpp:9-20). `HelperClient::start` sets `GST_PLUGIN_PATH_1_0` for all `gps-*` helper calls (studio/helperclient/helperclient.cpp:60-64), and `Controller::launchCommand` prepends it to `gst-launch-1.0` strings (studio/documents/document/controller.cpp:168-169). `registry_.reloadFactory(id)` invokes `gps-inspect element <id>` to update `FactoryCatalog` (studio/catalog/factorycatalog.cpp:106-143).

### Rename & Remove
- **Rename** (pluginlibrary.cpp:387-407): updates only `spec.longName` (via `updateSpec` for source plugins or `writeManifest` for `binaryOnly`); factory `id`, directory, and `.so` name remain unchanged (`*newId = id`, `emit renamed(id, id)`).
- **Remove** (pluginlibrary.cpp:409-452): collects all `moduleMembers` sharing `entry.module`, aborts if any is building, stages `.bin/<module>` and each member's `<pluginsDir>/<member>` into `.removed-<id>-XXXXXX`, calls `QFile::moveToTrash` (with rollback on failure), removes entries, calls `registry_.forgetFactory(member)` (factorycatalog.cpp:93-104), and triggers `registry_.reloadList()`.

---

## 3. Element SDK (`sdk/element`, `gps::elem`) Class Model & Contracts

### Base `Element` & Registration
- All SDK elements inherit `Element` and register directly as `GST_TYPE_ELEMENT` subtypes (`<name>_gps_type`) via `GPS_ELEM_DEFINE_PLUGIN` + `registerElement<T>` (sdk/element/include/gps_elem/register.h:10-56, sdk/element/src/element.cpp:849-891). Every element class must provide `static void describe(ElementClassBuilder&)` (register.h:13).
- `Element` (sdk/element/include/gps_elem/element.h:101-251) maps state transitions (element.cpp:630-768) to virtual `open()` (`NULL->READY`), `start()` (`READY->PAUSED`), `play()` (`PAUSED->PLAYING`), `pause()` (`PLAYING->PAUSED`), `unblock()` + `stop()` (`PAUSED->READY`), `close()` (`READY->NULL`), plus virtual hooks for caps/events/queries (`onSinkCaps`, `transformCaps`, `onSinkEvent`, `onSrcEvent`, `onSrcQuery`, `querySinkCaps`, `acceptSinkCaps`, `querySrcCaps`), allocation (`proposeAllocation`, `decideAllocation`), seeking/URI/clock (`onGap`, `onSeek`, `queryDuration`, `queryPosition`, `querySeeking`, `currentUri`, `setUri`, `provideClock`), and request pads (`onRequestSinkPort`, `onRequestSrcPort`, `onReleasePort`).

### Archetypes & Author Overrides (sdk/element/include/gps_elem/archetypes.h:15-458)
| Class | Base | Built-in Mechanics | Required / Primary Author Overrides |
| :--- | :--- | :--- | :--- |
| `SourceElement` (L15-65) | `Element` | Activates `"src"`, drives `TaskDriver` loop, pushes EOS on `GST_FLOW_EOS`. | Pure virtual `produce(SrcPort&)`; optional `start()` (caps setup before `SourceElement::start()`), `currentUri()`/`setUri()`. |
| `SinkElement` (L67-183) | `Element` | `setSinkRole(true)`, preroll CV wait until PLAYING, `ClockSync::waitForPts`, EOS/GAP/FLUSH handling. | Pure virtual `consume(Buffer&)`. |
| `TransformElement` (L185-238) | `Element` | Links `"sink"`->`"src"` internally, sets `DirectCallback`, forwards `STREAM_START` & `SEGMENT`. | Pure virtual `transform(Buffer&, SrcPort&)`. |
| `VideoFilterElement` (L240-347) | `TransformElement` | Negotiates `VideoInfo` (`m_inInfo`/`m_outInfo`), overrides `transform()` branching on `isInPlace()`. | `filterInPlace(VideoFrame&)` (in-place) or `transformCaps` + `filterOutOfPlace(const VideoFrame&, VideoFrame&)` (default `GST_FLOW_NOT_SUPPORTED`); optional `onVideoConfigured`, `isInPlace`. |
| `AudioFilterElement` (L349-457) | `TransformElement` | Negotiates `AudioInfo`, overrides `transform()` branching on `isInPlace()`. | `filterInPlace(AudioFrame&)` or `transformCaps` + `filterOutOfPlace(const AudioFrame&, AudioFrame&)`; optional `onAudioConfigured`, `isInPlace`. |
| `Element` (element.h:101) | — | Multi-port, `Mailbox`, `BoundedQueue`, `Sometimes`/`Request` pads. | `open()`, `start()`/`unblock()`/`stop()`, `onSinkCaps()`, `onSinkEvent()`. |

### Data, Port, Sync & Hardware Contracts
- **Primitives:** `Caps`, `VideoRawSpec`, `AudioRawSpec` (caps.h:14-79); `Buffer` (`ReadMap`, `WriteMap`, `ensureWritable`, `fromPod<T>`/`asPod<T>`, `copyMetadataFrom`) and `BufferList` (buffer.h:13-177); `VideoInfo` & `VideoFrame` (`mapRead`, `mapWrite`, `planeData`, `planeStride`, `pixelStride`, `row`, video.h:14-73); `AudioInfo` & `AudioFrame` (`mapRead`, `mapWrite`, `samples`, `planes`, `samplesAs<T>`, audio.h:15-91); `ByteStreamAdapter` (byte_stream.h:14-47); `BufferPool` & `DmaBufAllocator` (allocation.h:14-68).
- **`CustomMeta<T>`** (meta.h:60-190): requires copy-constructible `T`; registers `GpsCustomMetaAPI_<sanitized+FNV1a>` under a static mutex; provides `attach`, `get`, `getMutable`, `remove`, and copy-on-write `transformFunc`.
- **Ports & Coordination:** `SinkPort` (`Direct`, `Mailbox` `latest()`/`takeNew()`/`setDefault()`, `BoundedQueue` `pop()`/`tryPop()`, pull mode) & `SrcPort` (sticky events, `push`, `pushList`, `acquireBuffer`, port.h:75-257); `PropertyRegistry` (scalars, `std::string`, enums, property.h:44-286); `TaskDriver` (driver.h:14-55); `BarrierCoordinator` (`AllQueuesReady`, `PtsWindow`, barrier.h:16-58); `ClockSync` (clock.h:9-30).
- **DeepStream** (deepstream.h:17-100, deepstream.cpp:30-253): under `#ifdef GPS_ELEM_WITH_DEEPSTREAM`, provides `NvSurfaceBatch` (`mapRead`, `mapWrite`, `CpuPlaneGuard` with `NvBufSurfaceSyncForCpu`/`SyncForDevice`) and `NvBatchMeta` (`NvDsBatchMeta`/`NvDsFrameMeta`/`NvDsObjectMeta`).

---

## 4. Pipeline Export, Runtime SDK ABI & `INTEGRATION.md`

### Export Compilation (`PipelineCompiler` / `SharedLibPipelineExporter`)
- Entry points: `IPipelineExporter` (studio/pipelineexport/ipipelineexporter.h:29-34), `PipelineCompiler::compile` / `compileAsync` (studio/export/pipelinecompiler.cpp:29-153), `ExportDialog` (gui/mainwindow.cpp:747-780), and MCP tool `export_pipeline_so` (studio/agents/tools/export/export_tools.cpp:8-45).
- Steps (pipelinecompiler.cpp:32-132):
  1. Validates `moduleName` (`^a-za-z0-9_*$`, studio/export/modulename/modulename.cpp:8-15) and flattens template instances via `graph.toConf()` -> `gps::conf::read`.
  2. Finds unlinked `Always` sink pads and unlinked non-`Request` src pads as `<elem>_<pad>` `BoundaryPort`s (studio/export/boundaryports/boundaryports.cpp:10-47).
  3. Copies any custom plugin `.so` used in `flatGraph` to `<outputDir>/plugins/` and copies `include/gps_runtime/{abi.h,pipeline.hpp}` + `src/pipeline.cpp` into `<outputDir>/` (pipelinecompiler.cpp:63-93).
  4. Writes `<moduleName>_module.cpp`, `CMakeLists.txt` (links `PkgConfig::GST` `gstreamer-1.0` + `${CMAKE_DL_LIBS}`, studio/export/build/modulebuild.cpp:60-75), `INTEGRATION.md`, and `example_host.cpp`; runs CMake (`RelWithDebInfo`, `-G Ninja` if present) in `<outputDir>/build`; copies `lib<moduleName>.so` to `<outputDir>/lib<moduleName>.so`.
- **Dual-personality generated `<moduleName>_module.cpp`** (studio/export/source/modulesource.cpp:11-38):
  - **Tables & Bin** (moduletables.cpp:8-114, cescape.cpp:7-31, modulebin.cpp:15-267): embeds `kElements`, `kLinks`, `kParams` (all `GPS_PARAM_STRING`), and `kPorts`; `scanBundledPlugins()` uses `dladdr` to scan `<soDir>/plugins`; `buildGraphIntoBin()` creates elements, sets properties, requests pads, inserts `capsfilter`s, and connects `pad-added` dynamic links.
  - **Personality 1 — C99 ABI** (moduleabi.cpp:8-358): builds a `GstPipeline`, attaches `appsrc` (`gps_appsrc_<port>`) to boundary sink ports and `fakesink` (`gps_fakesink_<port>`, `signal-handoffs=TRUE`) to boundary src ports. `abiGetMetrics` reports elapsed wall time and static `-1.0` / `0` element placeholders (moduleabi.cpp:158-167,318-325).
  - **Personality 2 — `GstBin` plugin** (moduleplugin.cpp:8-199): `GST_PLUGIN_DEFINE` registering `GpsBin_<moduleName>` as factory `<moduleName>`, cloning inner `GParamSpec`s onto the bin and exposing boundary ports via `GstGhostPad`s. (Separate from `gstgpsconf`, which loads uncompiled `.conf` files from `GPS_PIPELINE_PATH` as `GstBin` elements, gstgpsconf.cpp:1-5,216-265).

### Runtime SDK (`sdk/runtime`) ABI & Loader
- `Pipeline::open` (sdk/runtime/src/pipeline.cpp:68-119) calls `dlopen(soPath, RTLD_NOW | RTLD_LOCAL)`, resolves `GPS_PIPELINE_MODULE_SYMBOL` (`"gps_pipeline_get_module_v1"`, sdk/runtime/include/gps_runtime/abi.h:10,67-97), verifies `abi_version == GPS_PIPELINE_ABI_VERSION` (`1u`), reads `Manifest` (`pipeline_name`, `pipeline_version`, `params`, `ports`), and invokes the 13 `GpsPipelineModuleV1` function pointers: `create`, `destroy`, `start`, `pause`, `stop`, `send_eos`, `wait_for_eos`, `set_param`, `get_param`, `push_frame`, `set_frame_callback`, `set_log_callback`, `get_metrics` (abi.h:76-92).

### Generated `INTEGRATION.md` Contents
Generated by `generateIntegrationDoc` (studio/export/docs/moduledocs.cpp:34-106):
1. Title, `lib<moduleName>.so` filename, version, and optional description (L37-40).
2. **Exposed Parameters** table (`Name | Target Element | Property`, or `_None_`, L41-52).
3. **Boundary Ports** table (`Port Name | Direction | Element.Pad | Caps`, or `_None (self-contained pipeline)_`, L54-65).
4. **C++ Host Usage (`gps::runtime::Pipeline`)** snippet and `g++ -std=c++17 example_host.cpp src/pipeline.cpp -Iinclude -ldl -lpthread -o example_host` build command (L67-75).
5. **Native GStreamer Plugin Usage** (`GST_PLUGIN_PATH=. gst-inspect-1.0` / `gst-launch-1.0`, L77-79).
6. **Host UI Team Integration Prompt** (L81-105; also produced standalone by `generate_host_integration_prompt` in export_tools.cpp:47-95).

---

## 5. Embedded Design Decisions Likely to Change & Modules That Know Them

1. **Build system & CMake rules:** CMake 3.16 minimum, `RelWithDebInfo`, Ninja/Makefiles selection, 5 hardcoded `pkg-config` GStreamer modules, 180 s sync timeout (`modulebuild`) vs 60 s MCP loop timeout, `apt install` hint string.
   - *Modules:* studio/plugins/scaffold/pluginscaffolder.cpp:361-373,420-431, studio/plugins/toolchain/plugintoolchain.cpp:22-23,67-80, studio/export/pipelinecompiler.cpp:112-119, studio/export/build/modulebuild.cpp:60-93, studio/agents/tools/plugins/plugin_tools.cpp:117, sdk/element/CMakeLists.txt:1-27, sdk/runtime/CMakeLists.txt:1-16.
2. **Compiler, flags, diagnostics & Linux ELF naming:** C++17, `c++` / `g++` binary names, GCC/Clang flags (`-Wall -Wextra`, `-Wl,--no-undefined`, `-Werror`), GCC/Clang diagnostic regex, `libgst<id>.so` / `lib<name>.so` naming, POSIX `dlopen`/`dladdr`/`LD_BIND_NOW`.
   - *Modules:* processenv.h:51-58, pluginscaffolder.cpp:425-428, plugintoolchain.cpp:109,146-157,186, pluginlibrary.cpp:56-59,287,467-470, pluginpaths.cpp:13, pipelinecompiler.cpp:120-121, modulebin.cpp:15-31, moduledocs.cpp:74, sdk/runtime/src/pipeline.cpp:3,70, gui/pluginstudio.cpp:118-131.
3. **Spec format & region markers:** `plugin.json` `"schema": 1`, `.build-status.json`, comment markers (`GPS_PLUGIN_SPEC`, `GPS_PLUGIN_PROPERTIES`, `GPS_PLUGIN_DEPENDENCIES`), scalar-only `PluginPropertyType` (no enum in spec despite `PropertyRegistry` enum support at property.h:224-250), OpenCV (`opencv4`) checkbox in wizard, and key mismatch (`default` vs `defaultValue`) in `agent_plugin`.
   - *Modules:* studio/pluginspec/pluginspec.cpp:14-23,225-292, pluginscaffolder.cpp:9-11,334-359, pluginlibrary.cpp:20-21,246-261, gui/dialogs/pluginwizard/pluginwizarddialog.cpp:268-294, gui/dialogs/plugineditor/plugineditorwindow.cpp:44-46, agent_plugin/gstpipestudio/skills/custom-element-sdk/SKILL.md:18-67.
4. **Archetype set & post-creation immutability:** 6 concrete archetypes + `Auto`, fixed port/caps rules per archetype, and prohibition on changing `id` or `resolvedArchetype()` after creation.
   - *Modules:* sdk/element/include/gps_elem/archetypes.h:15-458, pluginspec.h:8, pluginspec.cpp:131-144,185-199, pluginscaffolder.cpp:221-332, pluginlibrary.cpp:306-307, pluginwizarddialog.cpp:110,122,317-330.
5. **Runtime ABI v1 & exported module mechanics:** `GPS_PIPELINE_ABI_VERSION = 1u`, `"gps_pipeline_get_module_v1"`, 512-byte string buffers, all exposed params emitted as `GPS_PARAM_STRING`, CPU-copy `appsrc`/`fakesink` adapters, unpopulated `-1.0` element metrics, hardcoded `"MIT/X11"` license & repo URLs (and `pipe.open(...)` vs `Pipeline::open(...)` drift in prompt/skill text).
   - *Modules:* sdk/runtime/include/gps_runtime/abi.h:10-97, sdk/runtime/src/pipeline.cpp:80-115,130,183, moduletables.cpp:78-88, moduleabi.cpp:33-62,115-167,269-298,318-354, moduleplugin.cpp:195-197, export_tools.cpp:80-84, agent_plugin/gstpipestudio/skills/runtime-so-handoff/SKILL.md:21-23.
6. **Install, SDK & plugin paths:** `lib/gstpipestudio/{sdk,runtime_sdk}`, `<appDir>/../{sdk,runtime_sdk}`, `GPS_ELEMENT_SDK_DIR` / `GPS_RUNTIME_SDK_DIR` / `GPS_USER_DIR`, `<pluginsDir>/.bin`, `GST_PLUGIN_PATH_1_0`, and `<soDir>/plugins` `dladdr` scan.
   - *Modules:* CMakeLists.txt:28,34-44,88,96,113, processenv.h:24-58, apppaths.cpp:6-27, pluginpaths.cpp:5-20, helperclient.cpp:60-64, plugintoolchain.cpp:161-169, modulebuild.cpp:45-58, studio/export/build/CMakeLists.txt:2, modulebin.cpp:15-31.
7. **DeepStream / NVMM:** Hardcoded `/opt/nvidia/deepstream/deepstream` (`DS_ROOT`) and 3 libraries (`nvbufsurface`, `nvdsgst_meta`, `nvds_meta`), `GPS_ELEM_WITH_DEEPSTREAM`, `VideoNvmm` rejected by `VideoFilter`, `nv*`/`deepstream*` factory prefix check.
   - *Modules:* sdk/element/CMakeLists.txt:14,29-42,67-75, sdk/element/include/gps_elem/deepstream.h:5-18, pluginspec.cpp:17,111,194-195, gstreamer/inspect/inspector.cpp:56-57.

---

## 6. Qt Dependency Breakdown

- **Does NOT need Qt (zero Qt headers or libraries):**
  - `sdk/element` and all custom element `.so` plugins built against it (sdk/element/CMakeLists.txt:20-27, sdk/AGENTS.md:4, pluginscaffolder.cpp:381-431).
  - `sdk/runtime` (sdk/runtime/CMakeLists.txt:8-15, sdk/runtime/README.md:4), exported pipeline `lib<moduleName>.so` binaries, and generated `example_host.cpp` (modulesource.cpp:17-28, modulebuild.cpp:60-75, moduledocs.cpp:8-32).
  - Engine libraries and CLI/plugin gates (`pipeline/*`, `gstreamer/*`, `gps-inspect`, `gps-update`, `gps-run`, `gps-monitor`, `gps-import`, `gstgpsconf`, CMakeLists.txt:75-89), plus static `agent_plugin/` files.
- **Needs `Qt6::Core` only (no GUI/Widgets):**
  - `studio/pluginspec` (CMakeLists.txt:1), `studio/pluginstore` (CMakeLists.txt:1), `studio/pluginpaths` (CMakeLists.txt:1), `studio/helperclient` (CMakeLists.txt:1), `studio/pipelineexport` (CMakeLists.txt:1), and `studio/export/{modulename,boundaryports,cescape,source,docs,build}` (studio/export/source/CMakeLists.txt:1, studio/export/build/CMakeLists.txt:1).
- **Needs `Qt6::Gui` + `Qt6::Network` (headless-capable via `QGuiApplication` / `QT_QPA_PLATFORM=offscreen`, no `QtWidgets`):**
  - `studio/plugins` (`PluginLibrary`, studio/plugins/CMakeLists.txt:6), `studio/plugins/scaffold` (CMakeLists.txt:1), `studio/plugins/toolchain` (CMakeLists.txt:1), `studio/export` (`PipelineCompiler`, studio/export/CMakeLists.txt:7), `studio/agents/tools/{plugins,export}` (plugin_tools CMakeLists.txt:1, export_tools CMakeLists.txt:1), `studio/CMakeLists.txt` (`gps_studio`, L7,47), and `gps-mcp` (CMakeLists.txt:91-95, gps-mcp.cpp:172-176).
- **Needs `Qt6::Widgets`:**
  - `gui/pluginstudio` (pluginstudio.cpp:14-21), `gui/dialogs/{pluginwizard,plugineditor,export}` (pluginwizarddialog.cpp:6-18, plugineditorwindow.cpp:8-29, exportdialog.cpp:4-10), `gui/mainwindow`, and `gstpipestudio` (CMakeLists.txt:107-115).
