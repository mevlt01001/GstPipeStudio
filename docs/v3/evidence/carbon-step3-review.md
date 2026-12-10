# Carbon — 3. adım tanımının incelemesi (2026-12-09)

> İncelenen: `docs/v3/step3-metrics-import.md` ilk taslağı. İşlenişi: o belgenin §9 bölümü.

Review of [step3-metrics-import.md], ranked by severity (`BLOCKER` → `FIX` → `NIT`), tagged with review dimensions `[Q1..Q5]`.

---

### BLOCKER

1. **`[Q3, Q2]` `RunHandle::waitUntil` cannot be implemented against `RunControl` and puts timing policy in a contract module.**
   - **Evidence:** [step3-metrics-import.md] vs [api.h], [gps-run/main.cpp], [module-guide.md].
   - `RunHandle` holds only `std::unique_ptr<RunControl>`, and `RunControl` exposes only `stop()` and blocking `wait()` — no `done()` / timed-wait method, and no handle to `RunObserver` (gates currently poll their own `observer->done`). Furthermore, hardcoding a 20 ms sleep loop in `engine.api` violates Guide §10 rules 1 & 3 (`engine.api` is pure interface, no timing constants). Add `virtual bool done() const = 0` (or `waitFor`) to `RunControl` (implemented in [local.cpp] and [supervisor.cpp], ensuring `waitUntil` still calls `control_->wait()` so `thread_.join()` happens-before returning).

2. **`[Q1, Q2, Q3]` Reusing `model::Plan` with native GStreamer names in `gst.parse` / `Runner::import` violates `Plan` invariants, corrupts `wire`, drops cycle rejection, changes warning text, and loses unlinked `requestSink` counts.**
   - **Evidence:** [step3-metrics-import.md], [L262-L266], [L283-L287], [L294-L300], [L323], [L362-L364] vs [plan.cpp], [L39], [L70], [wire.cpp], [L198-L205], [importer.cpp].
   - **Name & wire failures:** Valid `gst-launch` names with `-` or `.` (e.g. `tee name=my-tee`, `name=cam.0`, or hyphenated factory defaults) fail `model::check(plan)` (`[A-Za-z0-9_]` only) when `importCases` runs `Engine::validate(imported.plan)` ([L323]), and `.` in an element name silently corrupts `SrcPadKey`/`SinkPadKey` in `SupervisorEngine::import` because `wire::splitKey` splits on the first `.` ([wire.cpp]).
   - **Cycle regression (§8.4 fallacy):** In v2, [importer.cpp] called `conf::read`, which ran `Graph::validate` ([conf.cpp], [graph.cpp]) and rejected cyclic `gst-launch` pipelines (`queue name=q ! identity ! q.`) with `status:"error"` (exit `1`). In v3, `doc::readConf` is syntax-only ([conffile.cpp]), `gst.parse` appends cycle nodes ([L105]), and `doc.importing` skips plan validation ([L287]) — so `gps-import` writes an unrunnable cyclic `.conf` with `status:"ok"` (exit `0`).
   - **Warning mismatch:** In v2, `"<id>.<pad> links outside the imported graph"` uses the renamed `<factory>_<n>` ID (`identities.at(child)`, [importer.cpp], [L281]); `gst.parse` only knows GStreamer's native name.
   - **`requestSink` loss:** v2 counts `requestSink` from `child->sinkpads` ([importer.cpp]); deriving it from `Plan::links` ([L283]) loses unlinked Request sink pads (e.g. `compositor name=c sink_0::xpos=10 ! fakesink`).

3. **`[Q3]` `gst.pipeline` meter has a probe-teardown UAF trap, a `live` data race in `play()`, and drops dynamic sink pads.**
   - **Evidence:** [step3-metrics-import.md], [L194-L195] vs [pipeline.cpp], [L199-L200], [L504-L506], [L552-L555] and v2 [session.cpp], [telemetry.cpp], [L34-L48].
   - **Teardown UAF:** §3.2 ([L195]) reverses v2's teardown (*remove probes before `NULL`*, whereas v2 set `GST_STATE_NULL` first and destroyed `TelemetrySampler` after, [session.cpp]). `gst_pad_remove_probe` returns immediately without waiting for in-flight `onProbe` callbacks on `PLAYING` streaming threads, and `Impl::stop()` disconnects `pad-added` *after* `GST_STATE_NULL` ([pipeline.cpp]). Destroying `Probe`/`Node` state before `GST_STATE_NULL` causes use-after-free, and late `pad-added` can re-attach probes. Transition to `GST_STATE_NULL` first (or keep `Probe`/`Node` alive until `~Impl()` and disconnect `pad-added` first).
   - **`live` data race & missing `NO_PREROLL`:** `LivePipeline::play()` ([pipeline.cpp]) ignores `GST_STATE_CHANGE_NO_PREROLL`, and `Impl::live` ([pipeline.cpp]) is a plain `bool`. `gst_element_set_state(..., PLAYING)` starts streaming threads before returning, so writing `live` in `play()` races with pad probes reading `live` unless `live` is `std::atomic<bool>` (monotonic `false → true`, never overwriting `GstBaseSrc` liveness).
   - **Dynamic sink pads missed:** `Impl::onPadAdded` forwards to `onSrcPad`, which drops `GST_PAD_SINK` ([pipeline.cpp]). Request sink pads created dynamically during `PLAYING` (e.g. `decodebin ! compositor`, requested at [pipeline.cpp]) will never get sink probes unless `meter.cpp` listens for both `GST_PAD_SRC` and `GST_PAD_SINK` (and deduplicates `GstPad*` against initial pad enumeration).

4. **`[Q4]` Both v2 CLI acceptance tests silently exit `0` when assertions fail.**
   - **Evidence:** [cli_monitor_test.py], [cli_import_test.py], [clitest.py] vs [step3-metrics-import.md], [L243], [L324].
   - `clitest.check` / `check_eq` never throw; they only increment `clitest.failures` for `finish()`. Neither `cli_monitor_test.py` nor `cli_import_test.py` calls `sys.exit(finish(...))`, so both exit `0` even if every `check_eq` fails (and `cli_monitor_test.py` checks `len(lines) >= 1`, never requiring a single `"type":"sample"` line). v3 must add real CLI acceptance scripts under `v3/gates/gps-monitor/tests/` and `v3/gates/gps-import/tests/` (matching [cli_extra_test.py]).

---

### FIX

5. **`[Q1]` `dropRatePercent` formula produces `NaN` (instead of `-1`) on zero-delta QoS, breaking GUI checks; QoS format/reporter rules omitted.**
   - **Evidence:** [step3-metrics-import.md], [L177-L178], [L189] vs [telemetry.cpp], [L149-L150], [telemetrypanel.cpp], [L113-L114].
   - In v2, `dropRatePercent` is computed only when `qosProcessed + qosDropped > 0` (else `-1`). §1.1 says `-1` only when no QoS message arrived; a duplicate/zero-delta QoS message gives `0.0 / 0.0 = NaN`, for which `n < 0` in `TelemetryPanel` is `false` (rendering `"nan %"` instead of `"—"`). With `total > 0 ? ... : -1`, `MeterReading::qosSeen` is also unnecessary. Also specify v2's `format == GST_FORMAT_BUFFERS` filter (`processed != G_MAXUINT64 && dropped != G_MAXUINT64`) and per-`GstObject*` reporter cumulative baseline/reset accounting ([telemetry.cpp]).

6. **`[Q1]` §1.2/3 omits `G_VALUE_HOLDS_STRING` property extraction and `changedProperties` lacks element name / warning output.**
   - **Evidence:** [step3-metrics-import.md], [L128] vs [importer.cpp], [L32-L50], [value.cpp].
   - Calling `gst_value_serialize` on `G_TYPE_STRING` escapes spaces/quotes (corrupting e.g. `filesrc location` paths) and turns an explicit `""` into a `"<el>.<prop> could not be serialized"` warning. v2 uses `g_value_get_string` and guards the empty-text warning with `!G_VALUE_HOLDS_STRING`. Also `changedProperties(GObject)` in `gst.value` needs `GstObject*`/`GstElement*` (or a name string) plus a warnings vector to emit `"<el>.<prop> could not be serialized"`.

7. **`[Q1]` Additional v2 contract mismatches/omissions in §1:**
   - **`.conf` error prefix in `gps-monitor` vs `doc::planOfFile`:** v2 `gps-monitor` passes `conf::load`'s raw error (`"cannot read <path>"`, `"line N: ..."`) to `ErrorReply` without a `<path>: ` prefix ([gps-monitor.cpp], [conf.cpp]), whereas `gps-run`/`gps-update` prepend `path + ": "` ([gps-run/main.cpp], asserted by [cli_run_test.py]). `gst_init_check` failure also exits `2` with stderr only and *no* stdout `ErrorReply` ([gps-monitor.cpp], [gps-import.cpp] vs [step3-metrics-import.md]).
   - **Sample timing anchor:** v2 sets `begin = nowMs()` *before* build and `lastSample = begin` ([session.cpp], [L211], [L217]): no `t=0` sample unless setup+`play()` took `>= 250 ms`, `lastSample` advances to `nowMs()` (not `+= 250`), and the final sample fires on *every* run that entered `play()` (including runtime `error` or dynamic-pad `refused`, [session.cpp]).
   - **`gst_parse_launch` & probe edge cases:** (a) single-element descriptions (`"videotestsrc"`) return a non-bin `GstElement*` (`!GST_IS_BIN(root)` → `{root}`, and `gst_bin_iterate_elements` is non-recursive, [importer.cpp]); (b) recoverable `parseError != nullptr` with non-null `root` is still a hard failure ([importer.cpp]); (c) on `GST_STATE_CHANGE_FAILURE`, `probe()` warns `"the short probe could not start..."` *and* still polls the bus to capture `"probe stopped: <issue->message>"` using `issue->message` / `"unknown GStreamer error"` without `gst::errorText`'s debug suffix ([importer.cpp] vs [gst.cpp]); (d) `<fabrika>_<n>` replaces non-alphanumerics in `<fabrika>` with `'_'` ([graph.cpp]) and numbers `capsfilter`s *before* collapsing them (so `videotestsrc ! caps ! fakesink` yields `videotestsrc_0`, `fakesink_2`, `next=3`).

8. **`[Q2]` Section 2 levels and CMake `DEPS` fail `check_uses.py` and couple `engine.metrics` / `engine.supervisor` to GStreamer.**
   - **Evidence:** [step3-metrics-import.md] vs [check_uses.py], [module.cmake], [gps-run/CMakeLists.txt].
   - **Wrong levels & GStreamer linkage:** `gst.pipeline` is **L3**, so `engine.metrics` depending on `gst.pipeline` ([L121]) is **L4** (not L3), pushing `engine.local` to **L5** and gates to **L6** — and transitively linking `PkgConfig::GST` into pure-math `engine.metrics`. Put `MeterReading` in `engine.api` (L2) or `model.plan` (L1) so `engine.metrics` stays GStreamer-free at L3.
   - **False `DEPS` on supervisor & worker:** [L125] assigns `+ engine.metrics, + gst.parse` to `engine.local`, `engine.supervisor`, and `gps-engine-worker` together. Only `engine.local` uses them; `engine.supervisor` (GStreamer-free!) and `gps-engine-worker` keep unchanged `DEPS`.
   - **Missing direct `DEPS` (`check_uses.py` is non-transitive):** `gates/gps-monitor` ([L126]) omits `engine.api` (and `os.files` if it calls `os::pathList`); `gates/gps-import` ([L134]) omits `engine.api`.
   - **`gst.launchtext` exemption hole:** Because its name starts with `gst.`, [check_uses.py] allows `<gst/...>` in `gst/launchtext/*.cpp`, undermining its GStreamer-free GUI role ([L127], [L140]). Place it outside `gst.*` (e.g. `model.launchtext` / `doc.launchtext`) or deny `<gst/...>` for `gst.launchtext` in `check_uses.py`.

9. **`[Q2, Q3, Q5]` Missing `wire::ImportReply`, incomplete `wire` / `Frame` / `Worker::ask` mechanics, unchecked `probeMs`, and `pollBus` QoS starvation hazard.**
   - **`wire::ImportReply` missing:** §2 ([L124]) and §4.4 ([L304]) add worker `Imported` to `wire`, omitting CLI `ImportReply` (`{status, message, nativeName, elements, links, warnings}`, §1.2 [L76]); `gates/gps-import` does not depend on `json` and JSON keys belong exclusively to `wire` ([module-guide.md]).
   - **Current `v3/wire` gaps:** [v3/wire/wire.cpp] has no `std::uint64_t` visitor overloads, no negative-to-`null` `optional` helper, no `"type":"sample"` constant field (cf. v2 [pipeline/wire/wire.cpp], [L113], [L128-L132]), no `wire::sampleLine`, and `Frame::read<T>` rejects any frame with `kind_ != Kind::Result` ([v3/wire/wire.cpp]).
   - **`Worker::ask` stderr lines:** Generalizing `log(const string&)` to `progress(const Frame&)` ([L221]) needs a `Frame::log(std::string)` constructor so raw child `stderr` and non-JSON stdout lines ([worker.cpp], [L183], [L194-L195]) can still be forwarded; `SupervisorEngine::validate` ([supervisor.cpp]) must also adapt `ValidateOptions::log`.
   - **`Runner::import` `probeMs` bounds:** `SupervisorEngine::import` computes `watchdogMs = probeMs + kQueryTimeoutMs` ([L303]); both engines must check `0 <= probeMs <= policy::kMaxProbeMs` first (a negative `probeMs` can disable the watchdog, and v2 `importLaunch` checked `0..10000` in-library at [importer.cpp]).
   - **`pollBus` QoS handling:** Specify that `pollBus(timeoutMs)` ([L177], [pipeline.cpp]) returns `std::nullopt` immediately after consuming one QoS message (like child `ASYNC_DONE` at [L579]), rather than looping with a reset timeout that would starve 250 ms sampling and `stop()` under heavy drops.

10. **`[Q4]` End-to-end QoS IS testable, and critical `studio/`/`gui/`/`supervisor` behaviours lack planned tests.**
    - **False QoS untestability claim:** §3.7 ([L245-L247]) and §8.1 ([L357]) leave `pollBus → QoS → readMeter` untested, but the repo already has a deterministic real-GStreamer QoS fixture in [03-qos-drops.conf] and [demo_capture.cpp] (`videotestsrc is-live=true ! queue ! identity sleep-time=80000 ! fakesink sync=true qos=true max-lateness=1000000`).
    - **v2 consumer behaviours unguarded by planned tests:**
      - `RunSession` ([runsession.cpp], [L48-L60]) and MCP `probe_pipeline_metrics` ([pipeline_tools.cpp]) interrupt `gps-monitor` with `SIGTERM` and require streamed `"type":"sample"` lines (`null` unknowns, all 11 element keys), final `"status":"interrupted"` with exit `0`, exit `1` on `refused` (vs `gps-run`'s `3`), exit `2` + `ErrorReply` on bad `.conf` (vs `gps-run`'s `1`), `GPS_TEMPLATE_PATH` expansion, and stdout fd-1 isolation (`fakesink dump=true`).
      - GUI mixer multi-branch import ordering ([real_tools_test.cpp]: 6 sources into `compositor.sink_0..sink_5` keeping `sink_%u` link order) and `ImportReply::warnings` propagation ([launchimport.cpp]).
      - `supervisor_test` isolation cases ([supervisor_test.cpp]): crashing/hanging worker during `SupervisorEngine::import` (proving fresh-worker isolation) and sample delivery prior to a mid-run worker crash.

11. **`[Q5]` Missing specifications: `os::writeFileAtomic` contract, `doc::planOfFile` signature, `module-guide.md` sync, and `v3/CMakeLists.txt`.**
    - `os::writeFileAtomic` ([L133], [L312]): needs an error-returning signature (`std::optional<std::string>`) to populate `ImportReply::message` ([gps-import.cpp]) and must preserve v2 [pipeline/files/files.cpp] guarantees: create parent directories (relied on by [real_tools_test.cpp]), temp file in target's parent directory (not `/tmp`, avoiding `EXDEV`), symlink target replacement, permission preservation, and file + directory `fsync`.
    - `doc::planOfFile` ([L123]): specify exact signature taking template search paths from the gate (`GPS_TEMPLATE_PATH` must not be read inside `doc.planning`).
    - Guide & build sync ([module-guide.md] rule 4): list updates to `module-guide.md` §2/§4/§5/§6/§7/§9 for `C5a`, `C5b`, `C48` (`doc.importing`), 5th worker lifetime, and `Runner::import`, plus adding the 6 new directories to [v3/CMakeLists.txt].

---

### NIT

12. **`[Q2]` Three minor DRY leftovers:**
    - `padOrigin` is duplicated *twice* in `gst.pipeline` ([pipeline.cpp] for src pads *and* [L390-L396] for sink pads); §2 ([L128]) cites only `205-211`.
    - `gps-engine-worker` ([gates/gps-engine-worker/main.cpp]) holds a *third* copy of the 20 ms stop-polling loop alongside `gps-run` and `gps-monitor` (§7 #10 mentions only two gates).
    - `suffixOf` (`<name>_<digits>` parsing in [conffile.cpp]) is the inverse of `ElementNames` ([L131]) and belongs with it in `model.graph`.

13. **`[Q1]` CLI usage strings vs §1 synopses:**
    - v2 usage error texts omit `[--gst-*]` (`"gps-monitor <pipeline.conf> [--timeout-ms N]"` at [gps-monitor.cpp]; `"gps-import --output <pipeline.conf> [--probe-ms N] <pipeline description>"` at [gps-import.cpp], [L26]), and trailing `--probe-ms` without an argument prints the usage string rather than `"--probe-ms must be 0–10000"` ([gps-import.cpp]). Also note §4.1 omits `looksLikeLaunchText`'s `.conf`/comment rejection rules ([launchtext.cpp]) from §1.2/1, relying on verbatim carry-over.

---

**Verdict: `READY-WITH-FIXES`** (sub-steps 3a/3b and the module boundaries are sound, provided Blockers 1–4 and Fixes 5–11 are resolved in the spec before implementation).
