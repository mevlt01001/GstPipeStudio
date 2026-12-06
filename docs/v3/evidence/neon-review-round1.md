# Hostile-but-Fair Parnas & GStreamer Review of V3_MODULE_GUIDE_DRAFT.md

The draft has the right instinct—program family, Qt-free core, explicit secrets—but **five architectural blockers** make it unbuildable as written. Several splits follow execution flowcharts rather than secrets, the `uses` DAG has a cycle and level bugs, `Plan` breaks v2 features, and key process/packaging claims contradict GStreamer mechanics.

---

### Findings

**1. BLOCKER §4.1.1, §7 — `engine.local` and `engine.remote` cannot share one contract; `gst.registry` cannot fork or isolate in-process**
- **Wrong:** §7 treats in-process (`engine.local`) and child-process (`engine.remote`) as interchangeable deployment choices, while §4.1.1/§7 also asks `gst.registry` (L2) to load plugins in an "isolated registry" and fork crash-prone queries.
- **Why:** (GStreamer) `GstRegistry` is a process-wide singleton (`gst_registry_get()`); `dlopen`ed plugins and `GType`s cannot be unloaded, and `GST_REGISTRY_1_0=<tmp>` + `LD_BIND_NOW=1` require a fresh `exec`'d process (plugintoolchain.cpp). Calling `fork()` after `gst_init()` is POSIX UB/deadlock due to GLib/CUDA threads. Likewise, `gst_element_set_state(NULL)` deadlocks on hung streaming threads (stuck RTSP/V4L2 or unqueued tee), so only out-of-process `SIGKILL` guarantees validation timeouts (helperclient.cpp). (Parnas) C11 has 3 owners, and `gst.registry` (L2) gains an upward cycle to `wire` (L3) + worker (L9).
- **Fix:** Keep `gst.registry` strictly in-process. Put process supervision in one `engine.supervisor` module (`os.process` + `wire`) with 3 lifecycles: fresh isolated `exec` for plugin/element probes, cancellable `SIGKILL`able worker for `validate`, and long-lived worker for `run`. Drop the false claim that `engine.local` satisfies crash/timeout isolation.

**2. BLOCKER §4.1.1 — `gst.assemble` / `gst.drive` / `gst.probe` is flowchart decomposition**
- **Wrong:** Splits live pipeline execution into build (`gst.assemble`), run (`gst.drive`), and measure (`gst.probe`), with `policy.validation` (L4) above them.
- **Why:** (Parnas 1972) Splitting by execution phase fails when phases share one mutable data structure (`GstBin*`, `GstPad*`, dynamic pad table + lock). (GStreamer) `Sometimes` pads fire `pad-added` during `PAUSED`/`PLAYING` on streaming threads (`drive`), forcing `assemble` to link capsfilters and call `gst_bin_sync_children_states` mid-flight; validation polls builder state inside the bus loop (session.cpp, builder.cpp); `gst.probe` hooks the same `pad-added`, reads `pipeline`'s clock/`NO_PREROLL` live flag, and consumes `GST_MESSAGE_QOS` from `drive`'s bus (telemetry.cpp).
- **Fix:** Merge `gst.assemble`, `gst.drive`, and `gst.probe` into one `gst.pipeline` module hiding live-bin/pad/bus/probe state behind cohesive operations (`buildIntoBin`, `validate`, `run`). Keep pure thresholds/verdict rules in `policy.validation` and `policy.telemetry`.

**3. BLOCKER §5 — `Plan` omits `requestSrc` and misplaces caps-field `Param`s on the engine boundary**
- **Wrong:** `Plan::Element` drops `requestSrc` counts; `Plan::Param` includes link caps fields (`caps.<field>`) passed into `Engine::run(Plan, ParamValues, ...)`.
- **Why:** (GStreamer) Unlinked `Request` src pads (e.g., `tee`) must be requested before linking so validation attaches temporary ends and `import()` round-trips (builder.cpp, importer.cpp). In v2, caps-field params only work during template expansion (templates.cpp) and break in `Builder`/`gstgpsconf` (gstgpsconf.cpp), because `gst_element_link_pads_filtered` creates anonymous `capsfilter`s with no target `GParamSpec`, and mutating caps on a `PLAYING` link forces renegotiation. (Parnas) Resolving `ParamValues` inside `Engine::run` duplicates parameter application already needed in `doc.planning`.
- **Fix:** Add `requestSrc` to `Plan::Element` and distinguish src pad instances from sink request templates in `PadKey`. Have `doc.planning` resolve `ParamValues` (including caps fields) into concrete `props`/`caps` *before* `Engine::run(Plan, ...)`; keep `Plan::params` only for `gstgpsconf`/`ship` (naming explicit `capsfilter`s if runtime caps params are truly wanted, otherwise restricting runtime params to element properties).

**4. BLOCKER §4.2.5, §8 — Packaging `.conf` + `gst.assemble` overlooks GstBin static pad templates, sink ghost pads, `appsrc`/`fakesink`, and standalone linking**
- **Wrong:** Claims `ship` embeds `.conf` and links `gst.assemble` + `gst.drive` with no assembly codegen, citing `gstgpsconf` as proof.
- **Why:** (GStreamer) gstgpsconf.cpp registers zero class-level `GstPadTemplate`s (so `gst-inspect` and `gst_element_factory_list_filter` see no pads/caps) and ghosts only free *src* pads, omitting free *sink* pads. Real packaged modules need precomputed boundary-port metadata (static `ALWAYS`/`SOMETIMES` templates, boundaryports.cpp, moduleplugin.cpp), `appsrc`/`fakesink` adapters for C99 ABI framing (moduleabi.cpp), bundled custom plugin scanning, and static linking with hidden visibility so exported `.so`s run without `libgps-engine.so`.
- **Fix:** Add a `ship.boundary` secret/module, extend `gst.pipeline::buildIntoBin` to ghost both sink+src (including `Sometimes`) pads, statically link a slim runtime core into exported `.so`s, and generate only metadata/ABI/plugin-registration glue.

**5. BLOCKER §6 — `uses` DAG has a cycle, level errors, and omitted modules**
- **Wrong:** (a) `doc.conffile` (L2) vs `doc.templates` (L3): in v2 conf.cpp uses `templates` for reference-form I/O while templates.cpp uses `toConf()` for fingerprinting (**cycle**). (b) `forge.workshop` (L3) calls `forge.codegen` (L3) -> must be L4. (c) `doc.editrules` (L2) needs factory traits/templates from `engine.api` (L2) -> must be L3. (d) `gst.parse` (L2) drives parsed pipelines to `PLAYING` for `Sometimes` pads (importer.cpp) -> uses `gst.drive` (L3), so must be L4 or it duplicates C5. (e) `sdk.element`, `sdk.runtime`, `ship.integrationdoc`, and the GUI/MCP socket bridge are omitted from L0–L9.
- **Why:** (Parnas 1974/1979) An invalid `uses` DAG breaks subsetting and fails CMake wiring immediately.
- **Fix:** Make `doc.conffile` (L2) pure syntax (raw template-ref records, no expansion), `doc.templates` (L3) use it for fingerprinting, and `doc.planning` (L4) expand references. Move `forge.workshop`->L4, `doc.editrules`->L3, `gst.parse` above pipeline driving, and place all SDKs/bridge in the DAG.

**6. MAJOR §9 — Build order steps are not usable subsets; dependencies arrive too late**
- **Wrong:** Step 4 (`gps-element`) verifies plugins in an isolated subprocess, yet `engine.remote` + `gps-engine-worker` are built in Step 6. Step 5 (`gps-ship`) precedes `doc.templates` (Step 6), so it cannot ship template-using `.conf`s. Step 1 omits `json`, `wire`, `model.caps`, `os.files`, `os.places`; `sdk.element` is absent from Step 4; `gstgpsconf` is absent from all 7 steps.
- **Why:** (Parnas 1979) Every build increment must be self-contained and runnable using only earlier increments.
- **Fix:** Move `json`, `wire`, `model.caps`, `os.files`, `os.places`, and `gstgpsconf` into Steps 1–2; build the isolated worker/`engine.supervisor` in Step 2 so `gps-inspect`, `gps-validate`, and Step 4 `gps-element` all have real isolation; include `sdk.element` in Step 4 and `doc.templates` before Step 5 `gps-ship`.

**7. MAJOR §2 — Duplicate-owner secrets, multi-secret modules, and unnumbered modules**
- **Wrong:** Multi-owner: C11 (3 owners), C31 (`ai.transport` + `ai.clients`), C5 vs C9 (both own EOS/shutdown timeouts), C3 vs C36 (both encode caps-text <-> GType mapping, capstext.cpp). Multi-secret: `gst.base` (C1+C2), `gst.drive` (C5+C38, yet C38 element-attribution is also needed by build errors and QoS telemetry in telemetry.cpp). Unnumbered: `gst.probe`, `model.plan`, `json`, `geometry`, `ship.integrationdoc`, `forge.workshop`, `doc.session`, `ai.tools`.
- **Why:** (Parnas 1972/1985) Violates the draft's own §0 rule (one secret per module, one owner per secret).
- **Fix:** Split C31 into transport vs client-config installers; merge C5+C9; keep GType names strictly in `gst.value` (abstract types in `model.caps`); move C38 into `gst.pipeline`; assign one C-number to every leaf module.

**8. MAJOR §2 — Likely changes evidenced in v2 are missing from §2**
- **Wrong:** No secret or owner for: (1) GUI<->`gps-mcp` live-socket bridge (mcpbridge.h, cited in §7); (2) `.gpsstudio/history/` snapshots (versionhistory.cpp); (3) custom plugin library store, build-fingerprint cache, binary `.so` import, and GStreamer's 1-second mtime registry-invalidation quirk (pluginlibrary.cpp, plugintoolchain.cpp); (4) factory catalog cache & template library store (factorycatalog.h); (5) startup environment check & support report (startupcheck.h).
- **Why:** (Parnas 1985/1986) Unlisted secrets leak into `L9` composition roots or god-classes during coding.
- **Fix:** Add explicit secrets/modules (`ai.bridge`, `doc.versions`, `forge.store`, `doc.catalog`) or document explicit v3 feature cuts in §3.

**9. MAJOR §5 — `Engine` and `Workshop` leak internals, omit cancellation/streaming, and over-abstract**
- **Wrong:** `Engine::validate()` is synchronous with no cancel handle/token (contradicting §7 cancel-on-edit); `Engine::run()` takes `RunObserver&` by reference (async lifetime hazard) and omits log streaming and `RunHandle` control; `Engine::import()` drops `probeMs`, `warnings`, and `nativeName` (importer.cpp); `InspectQuery` packs 6 disparate queries into one union (gps-inspect.cpp). `Workshop` is a single-implementation `virtual` flowchart passing raw `Files`/`BuildReport` between steps and omitting `updateSpec` (marked-region edits), streaming logs, and cancellation.
- **Why:** (Parnas 1972 + Simplicity First) Interfaces must hide artifacts, match real control flow, and avoid single-implementation virtual abstractions.
- **Fix:** Add `CancelToken`/async handle to `validate()`, return `ImportResult{plan, nativeName, warnings}` with `probeMs`, split `inspect` or narrow its contract, and make `Workshop` a concrete facade using opaque plugin IDs with `updateSpec()` and streaming build callbacks.

**10. MAJOR §3, §8 — "`memory:NVMM` replaces `nv` prefix" and "zero element-specific code" contradict GStreamer/DeepStream**
- **Wrong:** Claims zero element-specific code and that pad memory features (`memory:NVMM`) replace v2's `nv` filter.
- **Why:** (GStreamer/DeepStream) DeepStream elements like `nvmsgconv`, `nvmsgbroker`, `nvdsosd`, and system-memory `nvvideoconvert` do not always advertise `memory:NVMM` on static templates, so filtering by `memory:NVMM` misses them. Also, core GStreamer plumbing (`queue`, `typefind`, `fakesink`, `capsfilter`, `appsrc`) is unavoidably named by the engine and packager (builder.cpp, moduleabi.cpp).
- **Fix:** Narrow §3 to "no vendor/user-element branching; only GStreamer core plumbing is named." Expose *both* pad memory features and plugin metadata (`plugin`, `klass`, `package`) as generic catalog facets.

**11. MINOR §4 — A-7E misclassifications and target over-fragmentation**
- **Wrong:** `ai.tools` (L8 adapter) is under Platform-Hiding (§4.1) instead of Faces; `doc.history` (C17 representation) is under Behavior-Hiding (§4.2) instead of Software-Decision (§4.3). Making every command and archetype a separate folder/CMake target plus tiny modules (`gst.probe`, `policy.run`, `ship.integrationdoc`, `doc.validationschedule`—debounce is GUI-only) balloons target count.
- **Why:** (Parnas 1985 + Simplicity First) A module is a cohesive work assignment hiding a substantial secret, not one CMake target per 40-line class.
- **Fix:** Reclassify `ai.tools` (Faces) and `doc.history` (Software-Decision); group commands and archetypes into two targets with internal per-variant `.cpp` files; fold tiny single-use leaves (`policy.run`, `ship.integrationdoc`) and keep UI debounce in `ui`.

**12. MINOR §6 — Unstated `uses` vs `calls` contract on `RunObserver` and injected timers**
- **Wrong:** §6 states the engine does not `use` GUI because results go through `RunObserver`.
- **Why:** (Parnas 1974/1979) If `RunObserver` runs synchronously on the bus-pumping thread, a blocking or throwing observer stalls EOS/error handling—so the engine *does* use the observer's termination/no-throw behavior.
- **Fix:** Specify non-blocking, no-throw observer invariants (or isolate delivery over a bounded queue/IPC) in `engine.api`.

---

### Top 5 Most Important Changes (Ordered)

1. **Redesign process isolation around GStreamer's actual failure modes (Finding 1):** Replace the interchangeable local/remote illusion and illegal `gst.registry` forking with one `engine.supervisor` supporting fresh `exec` (`GST_REGISTRY_1_0` + `LD_BIND_NOW=1`) for probes, `SIGKILL`able workers for `validate`, and long-lived workers for `run`—and build it in Step 2 (Finding 6).
2. **Collapse the `gst.assemble` / `gst.drive` / `gst.probe` flowchart split (Finding 2):** Merge them into one `gst.pipeline` module owning live `GstBin`/dynamic-pad/bus/probe state, keeping pure verdict/sampling policies separate.
3. **Fix the `Plan` and `Engine` boundary (Findings 3 & 9):** Add `requestSrc` to `Plan::Element`, resolve `ParamValues` (including caps fields) in `doc.planning` before `Engine::run()`, add cancellation to `validate()`, and return full `ImportResult`.
4. **Fix the `uses` DAG and build order (Findings 5 & 6):** Break the `doc.conffile`<->`doc.templates` cycle by separating raw `.conf` syntax from template expansion, correct `forge.workshop`/`doc.editrules`/`gst.parse` levels, and add missing Step 1–5 dependencies (`gstgpsconf`, `sdk.element`, worker, templates).
5. **Make `ship` GStreamer-complete (Finding 4):** Add boundary-port discovery (`ship.boundary`), static `ALWAYS`/`SOMETIMES` pad templates, sink+src ghost pads, `appsrc`/`fakesink` adapters, and static runtime linking into exported `.so`s.
