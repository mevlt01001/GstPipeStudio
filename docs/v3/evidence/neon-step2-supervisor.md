# v3 Step 2 Specification: `engine.supervisor` (C6) and `gates.gps-engine-worker`

**Module boundary:** `engine.supervisor` (L4, secret **C6**) owns child-process lifetimes, isolated-registry env, pipe framing/reaping, and kill escalation. Uses: `engine.api` (L2), `engine.policy` (L3), `wire` (L3), `os.files` (L0) — Qt-free and GStreamer-free. `gates.gps-engine-worker` (gate, no secret) wires `gst.base`, `engine.local`, `engine.policy`, and `wire` to stdio pipes.

---

## 1. Header Sketch (`engine/supervisor/supervisor.h` & `gates/gps-engine-worker`)

Step 2 extends [V3_CODE/engine/api/api.h] per [V3_MODULE_GUIDE.md] with `FactoryList`, `FactoryInfo`, `Report`, `CancelToken` (thread-safe `cancel()`, `cancelled()`, `onCancel(cb)`), and the five methods below. `SupervisorEngine` implements `Engine` via PIMPL so POSIX headers stay private:

```cpp
// supervisor.h – runs Engine operations in isolated gps-engine-worker child processes.
// Secret (C6): worker process lifetimes, isolated registry env (GST_REGISTRY_1_0, LD_BIND_NOW,
// GST_PLUGIN_PATH_1_0), pipe framing, watchdog and SIGTERM -> SIGKILL escalation.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "gst/base/log.h"  // or plain LogFn alias in engine.api to avoid gst.base dep

namespace gps::engine {

struct SupervisorOptions {
    std::string workerPath;               // resolved gps-engine-worker executable; supplied by gate, never searched here
    std::vector<std::string> pluginDirs;  // custom plugin binary dirs (e.g. plugins/.bin) from gate/os.places
    std::vector<std::string> gstArgs;     // optional --gst-* flags forwarded verbatim to worker argv
    long validateTimeoutMs = 0;           // 0 -> engine::policy::kDefaultValidateTimeoutMs
    std::function<void(const std::string&)> workerLog;  // optional sink for non-run worker stderr lines
};

class SupervisorEngine final : public Engine {
public:
    explicit SupervisorEngine(SupervisorOptions options);
    ~SupervisorEngine() override;  // stops and reaps all live child workers (SIGTERM -> SIGKILL)

    SupervisorEngine(const SupervisorEngine&) = delete;
    SupervisorEngine& operator=(const SupervisorEngine&) = delete;

    FactoryList factories() override;
    FactoryInfo factory(const std::string& name) override;
    FactoryList compatible(const model::CapsChoice& caps) override;
    FactoryList pluginFile(const std::string& path) override;
    Report validate(const model::Plan& plan, const CancelToken& cancel) override;
    RunHandle run(const model::Plan& plan, const model::ParamValues& values, const RunOptions& options,
                  std::shared_ptr<RunObserver> observer) override;

    void refreshRegistry();  // restarts idle registry/validate workers after custom plugin install

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace gps::engine
```

**Gate `gates/gps-engine-worker/main.cpp` (~90 lines, zero business rules):**
1. Redirect fd 1 to fd 2 and keep real fd 1 for JSON replies (exact `Output` pattern of [V3_CODE/gates/gps-run/main.cpp:33-51] and [common.h:21-42]) so plugin stdout prints go to stderr, never corrupting protocol frames.
2. Ignore `SIGPIPE`; install `SIGTERM`/`SIGINT` handler setting an atomic stop flag and arming `setitimer(ITIMER_REAL, policy::kStopForceKillMs)` ([V3_CODE/gates/gps-run/main.cpp:55-61]).
3. Call `gst::init(&argc, &argv, &why)`; on failure emit `{"id":0,"type":"error","error":"..."}` and exit 2.
4. Construct `engine::LocalEngine`; loop reading NDJSON lines from stdin via `wire`, dispatching to `LocalEngine`, writing JSON reply/event lines to saved fd 1 under a write mutex. Exit 0 on `shutdown` or stdin EOF.

---

## 2. Worker Protocol (Owned by `wire`, C7)

- **Transport & Framing:** 3 pipes per child (`stdin` requests, `stdout` NDJSON frames, `stderr` diagnostics) plus a `FD_CLOEXEC` exec-error pipe (4-byte `errno` on `execv` failure). One compact UTF-8 JSON object per `\n` line; no raw newlines inside strings (`json::escape`). 64 MiB max frame ceiling.
- **Request IDs:** monotonic `uint64_t id` assigned by supervisor (`1, 2, ...`; `0` = worker startup error). Every event/reply echoes `id` so late/stale frames are rejected cleanly.
- **Request frames (`supervisor -> worker`):**
  - `{"id":N,"op":"factories"}`
  - `{"id":N,"op":"factory","name":"videotestsrc"}`
  - `{"id":N,"op":"compatible","caps":"video/x-raw, ..."}` (empty string = any sink)
  - `{"id":N,"op":"pluginFile","path":"/abs/libgstfoo.so"}`
  - `{"id":N,"op":"validate","plan":{...},"timeoutMs":10000}`
  - `{"id":N,"op":"run","plan":{...},"values":{"k":"v"},"options":{"timeoutMs":0}}`
  - `{"id":M,"op":"cancel","target":N}` (asks active `run` to `RunHandle::stop()` or active `validate` to cancel)
  - `{"id":M,"op":"shutdown"}` (clean exit; stdin EOF is equivalent)
- **Reply / event frames (`worker -> supervisor`):**
  - Streaming log (0..K during `run`, optional during `validate`): `{"id":N,"type":"log","line":"..."}`
  - Terminal result (exactly 1 per request, reusing `wire` payload schemas incl. step-1 `RunResult` `status`/`message`/`element`/`ms`): `{"id":N,"type":"result","op":"...","data":{...}}`
  - Protocol/startup error (exactly 1): `{"id":N,"type":"error","error":"..."}`
- **Cancellation:**
  - `run`: worker runs `LocalEngine::run` on its engine thread while main thread keeps reading stdin; `cancel` calls `RunHandle::stop()` (EOS + `kEosWaitMs`) and returns `RunResult{End::Interrupted}`. If no terminal `result` arrives within `policy::kStopForceKillMs` + small IPC slack, supervisor escalates `SIGTERM` -> `SIGKILL`.
  - `validate`: worker executes `LocalEngine::validate` on a worker thread (so stdin `cancel` and `SIGTERM` both fire `CancelToken::cancel()` immediately); supervisor sends `SIGTERM` immediately on cancel/supersede and `SIGKILL` after `kKillAfterTermMs` if blocked inside GStreamer.

---

## 3. Three Process Lifetimes (Guide §7), Environment, Timings & Crashes

| Lifetime | Calls | Process policy |
|---|---|---|
| **1. Fresh isolated `exec`** | `pluginFile` | Fresh `fork`+`execv` per call with an empty temporary registry; never reused; temp dir deleted on exit/crash. Prevents irreversible registry pollution and post-`gst_init` fork hazards ([V3_MODULE_GUIDE.md:213]). |
| **2. Single killable worker** | `validate` | At most one validation worker active. Idle worker reused across clean completions for speed; on `CancelToken`, timeout, crash, or a superseding `validate()`, old worker gets `SIGTERM` -> `SIGKILL`, old caller gets `Cancelled`, new request spawns fresh ([V3_MODULE_GUIDE.md:214]). |
| **3. Long-lived workers** | `factories`, `factory`, `compatible`; `run` | One lazily spawned long-lived **registry worker** (mutex-serialized) for fast repeated queries; one dedicated **run worker** per active `RunHandle` streaming log/telemetry lines until EOS/stop/timeout ([V3_MODULE_GUIDE.md:215-216]). |

**Exact environment rules (applied in child between `fork` and `execv`; all supervisor FDs `FD_CLOEXEC`; `prctl(PR_SET_PDEATHSIG, SIGTERM)`):**
- **Normal workers (`registry`, `validate`, `run`):** inherit parent env; if `options.pluginDirs` has dirs containing `libgst*.so`, prepend them (deduplicated, `:`-joined) to inherited `GST_PLUGIN_PATH_1_0` (falling back to `GST_PLUGIN_PATH` because GStreamer ignores the unversioned var once `GST_PLUGIN_PATH_1_0` is set, per [studio/pluginpaths/pluginpaths.cpp:15-19]) and set `GST_PLUGIN_PATH_1_0`. Do not modify `GST_REGISTRY_1_0` or `LD_BIND_NOW`.
- **`pluginFile` worker:** create unique temp dir via `os.files`; override `GST_REGISTRY_1_0=<tmp>/registry.bin`, `LD_BIND_NOW=1` (catches unresolved symbols at load time), and clear `GST_PLUGIN_PATH_1_0=""` and `GST_PLUGIN_PATH=""` (prevents installed plugins from shadowing the `.so` under test, per [studio/plugins/toolchain/plugintoolchain.cpp:183-186]).

**Timing ownership (`engine.policy` C18 vs `engine.supervisor` C6):**
- **`engine.policy` (C18 — domain/pipeline behavior):** `kEosWaitMs = 1500`, `kStopForceKillMs = 2000`, `kMaxTimeoutMs = 86'400'000` ([V3_CODE/engine/policy/policy.h:11-13]); step 2 adds `kDefaultValidateTimeoutMs = 10'000` ([gstreamer/session.h:16]), `kValidateUnknownGraceMs = 500`, `kValidateLiveCapsGraceMs = 400`, `kValidateLiveIdleGraceMs = 1500` ([gstreamer/session.cpp:9,75-76]).
- **`engine.supervisor` (C6 — IPC/process mechanics only):** `kKillAfterTermMs = 2000` (`SIGTERM` -> `SIGKILL` grace, [studio/helperclient/helperclient.h:39], [gui/tests/ux_test.cpp:421-422]), `kValidateWatchdogGraceMs = 2000` (parent watchdog = `validateTimeoutMs + 2000 ms`, [studio/documents/document/validation/execute/executionbackend.cpp:56-57]), `kQueryTimeoutMs = 30'000` (watchdog for `factories`/`factory`/`compatible`/`pluginFile`, [studio/catalog/factorycatalog.cpp:21], [studio/plugins/toolchain/plugintoolchain.cpp:188]), `kPollSliceMs = 20`. For `run` stop escalation, supervisor reads `policy::kStopForceKillMs` directly.

**Worker death mid-request:** `poll()` sees stdout EOF (`POLLHUP`/`read == 0`), drains remaining stderr, and reaps with `waitpid()` (zero zombies). Status decodes `WIFSIGNALED` (`"worker crashed (signal N)"`), `WIFEXITED` (`"worker exited unexpectedly (code N)"`), or exec-pipe `errno` (`"gps-engine-worker failed to start: ..."`).
- `run`: flushes remaining stderr to `observer->log`, delivers `RunResult{End::Error, msg, "", ms}` to `observer->finished` and `wait()` (never hangs).
- `validate`: returns `Report` with `Crashed`/`Hung`/`Cancelled` + message, clears worker slot so next call spawns fresh.
- `factories`/`factory`/`compatible`: drops dead registry handle so next call respawns; retries once *only* if write failed (`EPIPE`) before worker saw the request (idle death), never on mid-request crash.
- `pluginFile`: removes temp registry dir unconditionally and returns error with signal + stderr tail.

---

## 4. v2 Evidence and v3 Ownership Mapping

| v2 location (`file:line`) | What v2 does today | v3 owner |
|---|---|---|
| [studio/helperclient/helperclient.h:28-34], [studio/helperclient/helperclient.cpp:10-14] | `HelperPaths::helper` resolves `gps-*` executables | `os.places` (C8) + program gate (passes `workerPath`) |
| [studio/helperclient/helperclient.h:36-77], [studio/helperclient/helperclient.cpp:16-125] | `QProcess` spawn, `GST_PLUGIN_PATH_1_0` env (`:60-63`), watchdog (`:48-51,66`), `SIGINT`/`SIGTERM`->`SIGKILL` (`:39,69-80`), line framing (`:82-99`), crash/timeout outcomes (`:101-125`) | `engine.supervisor` (C6) + `wire` (C7) |
| [common.h:21-100] | fd 1->2 redirect (`:21-42`), `SIGINT`/`SIGTERM` + `alarm(2)` (`:46-58`), `initGst` (`:69-79`), `--timeout-ms` (`:82-100`) | `gates.gps-engine-worker` & CLI gates, `gst.base` (C1), `engine.policy` (C18), `wire` (C7) |
| [studio/documents/document/validation/execute/executionbackend.h:10-30], [executionbackend.cpp:9-70] | Single active validator + supersede (`:10-14,50-54`), temp `.conf` (`:16-22`), `timeout+2s` watchdog (`:56-59`), crash/hung/cancel mapping (`:33-42`), suspect attribution (`:43-46`) | `engine.supervisor` (C6; no temp `.conf`, `Plan` over pipe) + `doc.validationschedule` (C26; suspect attribution) |
| [studio/documents/document/validation/validationsession.cpp:7-85], [documenttiming.h:5-9], [slowwatch.h:12-13] | Validation debounce (35 ms), slow-watch (2 s / 15 s), cancel flow | `doc.validationschedule` (C26) |
| [studio/plugins/toolchain/plugintoolchain.cpp:176-202], [pluginlibrary.cpp:495-520] | `PluginModules::inspect`: temp `GST_REGISTRY_1_0`, empty `GST_PLUGIN_PATH*`, `LD_BIND_NOW=1`, 30 s `gps-inspect plugin-file` | `engine.supervisor` (C6, `pluginFile`) + `os.files` (C9); CMake `QProcess` (`:25-142`) -> `os.toolchain` (C11) |
| [studio/pluginpaths/pluginpaths.cpp:5-20] | `.bin` subdir lookup and `GST_PLUGIN_PATH_1_0`/`GST_PLUGIN_PATH` merge | `os.places` (C8) + `engine.supervisor` (C6) |
| [studio/documents/document/run/runsession.cpp:8-70] | Spawns `gps-run`/`gps-monitor` via temp `.conf`, `SIGINT` + `kMonitorKillMs=2000`, streaming lines | `engine.supervisor` (C6) + `doc.session` |
| [studio/catalog/factorycatalog.cpp:20-53,168-193] | One-shot `gps-inspect` per query (30 s timeout) | `engine.supervisor` (C6, long-lived registry worker) + `doc.library` (C27) |
| [studio/environment/startup/startupcheck.cpp:10,26-82], [launchimport.cpp:8-29] | Spawns `gps-inspect version` (20 s) / `gst-inspect-1.0`; spawns `gps-import` (13 s) | `doc.environment` (C36); `engine.supervisor` (C6) + `gst.parse` (C5) |
| [studio/agents/tools/pipeline/pipeline_tools.cpp:268-311,323-395] | MCP 30 s validation wait; spawns `gps-monitor` via `HelperClient` + `interrupt(2000)` | `commands` (C34) / `ai.tools` -> `engine.api` |
| [processenv.h:36-61], [main.cpp:89-91], [gps-mcp.cpp:18] | GUI/MCP gates read `GPS_BIN_DIR`/`GPS_UPDATE_TIMEOUT_MS` and wire `HelperPaths` (`gui/` itself spawns no helpers outside `gui/tests/`) | Program gates (`gstpipestudio`, `gps-mcp`) + `os.places` (C8) |
| [gps-update.cpp:8-31], [gps-run.cpp:8-46], [gps-inspect.cpp:68-87], [gps-monitor.cpp:6-22], [gps-import.cpp:7-41], [gstreamer/gst_engine.cpp:4-18] | Standalone helper CLIs and in-process `GstEngine` wrapper | v3 CLI gates (`gps-validate`, `gps-run`, `gps-inspect`, `gps-monitor`, `gps-import`) + `gates.gps-engine-worker` -> `engine.local` (C45) |

---

## 5. Contract Tests and Extra Isolation Tests

1. **Shared `Engine` Contract Suite (runs on both `LocalEngine` and `SupervisorEngine`):**
   - Factor [V3_CODE/engine/local/tests/local_test.cpp:77-195] into `engine/api/tests/engine_contract.h` (`runEngineContract(Engine&)`): all 15 step-1 `run` cases (`run_eos`, `run_param`, `run_bad_value`, `run_unknown_param`, `run_stop` `<2 s` + whole frames + observer log lines, `run_timeout`, `stop_during_async`, `run_unknown_factory`, `run_free_src`, `run_link_refused`, `run_request_pads`, `run_sinkpad_props`, `run_sometimes_pad`, `run_missing_sometimes`, `run_error_attribution`).
   - Add step-2 contract cases: `factories()` includes stock elements, `factory()` returns pad templates/properties and errors on unknown name, `compatible()` filters by caps, `validate()` succeeds on complete/incomplete plans (temporary ends), reports bad caps/missing pads, and honors timeout.
2. **Supervisor-Only Isolation Tests (`engine/supervisor/tests/supervisor_test.cpp`):**
   - **Hung element killed (SIGTERM ignored):** fake worker ignoring `SIGTERM` (mirroring [gui/tests/fake/gps-update:241] and [gui/tests/ux_test.cpp:406-425]) during `validate` and `run`. Verify escalation to `SIGKILL` (`1900 <= ms < 4500`), child PID is dead (`ESRCH`, no zombie), and a subsequent real call succeeds.
   - **Worker crash mid-request:** fake worker raises `SIGSEGV` during `validate`, mid-`run` (after streaming log lines), and during `factory()`. Verify supervisor stays alive, reports signal 11, delivers earlier logs + `finished()`, and respawns cleanly on next call.
   - **Plugin file isolation:** verify `pluginFile(so)` executes a fresh PID with `GST_REGISTRY_1_0` in a temp dir (deleted afterward), `LD_BIND_NOW=1`, empty `GST_PLUGIN_PATH*`; an `.so` with an unresolved symbol fails immediately; a crashing `.so` leaves the registry worker intact; probed `.so` does not leak into subsequent `factories()`.
   - **Cancel latency & supersede:** cooperative `CancelToken::cancel()` during slow `validate` and `RunHandle::stop()` on live `run` complete in `< 500 ms`; a second `validate()` while one is blocked cancels/kills the first PID and returns the second's `Report`.
   - **Framing & lifecycle hygiene:** noisy stdout from a plugin does not break JSON replies; missing `workerPath` fails immediately without hanging; destroying `SupervisorEngine` with active workers reaps every child PID.

---

## 6. Risks and Open Decisions

1. **DEPS alignment (`os.places` vs gate injection):** [V3_MODULE_GUIDE.md:195] lists `engine.supervisor -> os.places`, conflicting with §7's "no module finds its sibling" and stateless shared modules. **Recommendation:** inject `workerPath` and `pluginDirs` via `SupervisorOptions` from the gate; depend on `engine.api`, `engine.policy`, `wire`, `os.files` (remains L4) and update guide §6 in the same commit.
2. **Stale registry after custom plugin install:** long-lived registry and idle validate workers hold an in-memory `GstRegistry` snapshot. **Recommendation:** add `virtual void refreshRegistry() {}` to `Engine` (`LocalEngine`: `gst_update_registry()`; `SupervisorEngine`: restarts idle registry/validate workers) so `forge.workshop`/`doc.library` stay interface-only.
3. **Idle validate worker reuse vs fresh `exec`:** fresh `exec` per edit adds ~150–300 ms latency; reusing an idle worker risks state/memory leaks from third-party/DeepStream plugins. **Recommendation:** reuse the idle validate worker across clean runs, kill+respawn on cancel/timeout/crash/supersede/`refreshRegistry()`, and add an optional max-reuse counter inside C6 if leaks appear.
4. **Concurrent `run()` isolation:** multiplexing two runs inside one worker lets one crashing pipeline kill the other. **Recommendation:** spawn one dedicated `gps-engine-worker` per `RunHandle` (long-lived for that run's lifetime).
5. **Orphan workers on parent `SIGKILL`:** if GUI/MCP is hard-killed, live workers could hold cameras/GPUs. **Recommendation:** set `prctl(PR_SET_PDEATHSIG, SIGTERM)` after `fork()` (re-checking `getppid()`) plus stdin-EOF shutdown with `setitimer` kill fallback in `gps-engine-worker`.
6. **Stdout/stderr pipe deadlock on large replies:** `factories()` on DeepStream can emit multi-MB JSON while GStreamer logs to stderr. **Recommendation:** drive stdin write, stdout read, stderr read, and cancel-wakeup fd in one non-blocking `poll()` loop inside `engine.supervisor`.
