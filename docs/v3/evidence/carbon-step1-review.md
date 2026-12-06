# GstPipeStudio v3 Step-1 Consistency Review

## 1. Secrets

- **Unassigned leaf secret (`engine.local`) and rule mismatch (`engine.api`)**
  - **Where:** [V3_MODULE_GUIDE.md] (§2, §4.2, §10.1, §11 Neon #7) and [STEP1_SPEC.md] (§1, §9).
  - **What is wrong:** Guide §10.1 and §11 require every leaf module to hide one numbered secret (`C#`), yet `engine.local` has `—` in §1 while hiding the in-process worker thread, bus-poll loop, and bounded `RunObserver` queue capacity.
  - **Why it matters:** Breaks mechanical governance checks (§10.1) and leaves queue capacity/poll cadence without an explicit secret owner.
  - **Smallest fix:** Add `C45` in `V3_MODULE_GUIDE.md` §2 for `engine.local`'s in-process execution loop/queue, and exempt pure contract `engine.api` in §10.1.

- **GStreamer types (`<gst/gst.h>`, `GstBin*`) exposed outside `gst.*`**
  - **Where:** [STEP1_GST_PIPELINE.md] (§1, lines 14, 106–123) and [STEP1_SPEC.md] (§12 #3) vs. [V3_MODULE_GUIDE.md] (§5, §10.3).
  - **What is wrong:** `gst/pipeline/bin_host.h` includes `<gst/gst.h>` and allows `ship.package` (L5, outside `gst.*`) to include it.
  - **Why it matters:** `ship.package` is a build-time packager/code-generator (only its *generated* `.so` plugin holds a `GstBin*`); letting `ship.package` include `<gst/gst.h>` leaks C1/C3 outside `gst.*`.
  - **Smallest fix:** Restrict `bin_host.h` to `gstgpsconf`, generated runtime glue, and `gst.pipeline` tests (remove `ship.package` itself).

- **Pad-naming secret (C40) leaked into `gst.pipeline`**
  - **Where:** [STEP1_SPEC.md] (§2) and [STEP1_GST_PIPELINE.md] (§1 lines 37, 47–56; §3.5 line 155; §5 line 204).
  - **What is wrong:** `model.padkey` only converts `SrcPadKey` to/from text, leaving `gst.pipeline` to parse `%u`/`%d` slots for `0..63` request-pad fallback ([gst_element_creator.cpp]) and to format raw `<element>.<identity>` strings in `GhostPort`, `LinkRefusal`, `missingPads`, and `freeSrcPads`.
  - **Why it matters:** Any change to pad identity or request-template naming edits both `model.padkey` and `gst.pipeline`.
  - **Smallest fix:** Add `%u`/`%d` slot expansion and `<element>.<pad>` formatting/types (`SrcPadKey`/`SinkPadKey` on `LinkRefusal`/`Snapshot`) to `model.padkey`.

- **Shutdown timeout hardcoded in `gps-run` gate**
  - **Where:** [STEP1_SPEC.md] (§10, line 165) vs. [V3_MODULE_GUIDE.md] (§2.2 C18, §10.3, §10.5).
  - **What is wrong:** `gps-run` hardcodes a `2 s` `SIGALRM` self-kill timer coupled to `engine.policy`'s `eosWaitMs = 1500` (§8).
  - **Why it matters:** Violates §10.3 (timeouts live only in their owners) and §10.5 (gates hold no rules); raising `eosWaitMs >= 2000` in `engine.policy` would silently kill `gps-run` mid-EOS.
  - **Smallest fix:** Move `stopForceKillMs` (`> eosWaitMs`) into `engine.policy` (C18) and read it from `gps-run` (adding `engine.policy` to `gps-run`'s uses, alongside `--timeout-ms` range validation).

## 2. Uses & Levels

- **`engine.api` (L2) uses unlisted `model.caps` (L0)**
  - **Where:** [STEP1_SPEC.md] (§1 lines 27, 35; §7 line 111) vs. [V3_MODULE_GUIDE.md] (§5 line 157).
  - **What is wrong:** `engine.api` is written in full in Step 1 (`Engine::compatible(const CapsChoice&)`), but `CapsChoice` belongs to `model.caps` (L0), which §1 line 35 removes from Step 1.
  - **Why it matters:** Unlisted dependency; `engine.api` cannot compile.
  - **Smallest fix:** Restore `model.caps` (L0 `CapsChoice` struct) to Step 1.

- **Potential upward `L1 -> L2` uses in `model.plan` and `gst.value`**
  - **Where:** [STEP1_SPEC.md] (§3 line 66) and [STEP1_GST_PIPELINE.md] (§4 line 179).
  - **What is wrong:** `model.plan` (L1) uses `ParamValues` (`Plan::checkValues`), shown under `engine.api` (L2) in Guide §5; `gst.value` (L1) is given `describeProperty` and `structuresOf` ([nativeinfo.cpp]), whose v2 return types (`PropertyInfo`, `StructureInfo`) lived in catalog/runtime headers (now L2 `gst.registry`/`engine.api`).
  - **Why it matters:** Either placement creates an illegal `L1 -> L2` dependency.
  - **Smallest fix:** Define `ParamValues` in `model.plan` (L1) and property/caps descriptor structs in `gst.value` (L1) or `model.caps` (L0).

- **Level formula `1 + max(used)` mismatches on `doc.planning`, `gps-run`, and `engine.policy`**
  - **Where:** [STEP1_SPEC.md] (§1 lines 30–33, §6, §8, §9 line 150) and [V3_MODULE_GUIDE.md] (§6 lines 178–197).
  - **What is wrong:** (a) In Step 1, template-free `doc.planning` uses only `model.graph` (L1) and `model.plan` (L1), giving **L2**, not L4. (b) `gps-run` uses at most L4 (`engine.local`), giving **L5**, not L9 (even in full v3). (c) `engine.policy` is L3 only if it uses an L2 module: Guide §6 line 197 says `engine.api` (`Report`), whereas `STEP1_SPEC.md` §9 line 150 implies `gst.pipeline` (`Snapshot`), contradicting §8 ("knows no GStreamer").
  - **Why it matters:** Computed CMake DAG levels will not match the tables, and `engine.policy` risks coupling to `gst.pipeline`.
  - **Smallest fix:** Clarify that table levels are full-v3 ceilings (`doc.planning` is L2 in Step 1; gates sit at `1 + max(used)`), and keep `engine.policy` depending only on `engine.api` (L2) and `model.plan` (L1).

## 3. Contradictions Between the Three Specs

- **Missing planned pad outcome: `Refused` (exit 3) vs. `Error` (exit 1)**
  - **Where:** [STEP1_SPEC.md] (§7 line 119, §9 lines 150–152) vs. [STEP1_SPEC.md] (§11 `run_missing_sometimes`, line 189).
  - **What is wrong:** §7 defines `End::Refused` as *"a free src pad, a planned pad never appeared, or a link was refused"* and §9 maps `missingPads` to `Refused`, whereas §11 `run_missing_sometimes` expects `Error`.
  - **Why it matters:** Directly contradicts itself on `RunResult::End` and exit code (`3` vs. `1`).
  - **Smallest fix:** Remove *"a planned pad never appeared"* from `Refused` in §7 and map `missingPads` (Always and Sometimes) to `End::Error` in §9 (matching §11 and v2 [session.cpp]).

- **`Engine::run` signature cannot carry `--timeout-ms`**
  - **Where:** [V3_MODULE_GUIDE.md] (§5 line 160) and [STEP1_SPEC.md] (§7, §9 line 147) vs. [STEP1_SPEC.md] (§8 line 142, §9 line 154, §10 line 159, §11 `run_timeout`).
  - **What is wrong:** `Engine::run(const Plan&, const ParamValues&, std::shared_ptr<RunObserver>)` has no `timeoutMs`/`RunOptions` parameter, yet `engine.local::run` is required to time out and emit `End::Timeout` (external `RunHandle::stop()` produces `End::Interrupted`).
  - **Why it matters:** `--timeout-ms` and `run_timeout` cannot work through `Engine`.
  - **Smallest fix:** Add `const RunOptions& = {}` (`int timeoutMs = 0`) to `Engine::run` in Guide §5 and `STEP1_SPEC.md` §7/§9.

- **Step-1 scope of `gst.pipeline` (`STEP1_SPEC.md` vs. `STEP1_GST_PIPELINE.md`)**
  - **Where:** [STEP1_SPEC.md] (§0 line 12, §1 line 28) vs. [STEP1_GST_PIPELINE.md] (§1, §2, §5 tests 2–4, 8, 10, 15, 16).
  - **What is wrong:** `STEP1_SPEC.md` defers `BinHost`, temporary ends, and probes to Steps 2–3, while `STEP1_GST_PIPELINE.md` specifies them and includes 7 contract tests for them in Step 1.
  - **Why it matters:** Implementers following §1 line 28 will fail 7 of 17 `gst.pipeline` contract tests.
  - **Smallest fix:** Build `gst.pipeline` complete in Step 1 (it needs no Step-2+ dependencies) or mark tests 2–4, 8, 10, 15, 16 as Step 2–3 in `STEP1_GST_PIPELINE.md`.

- **`LogFn` home vs. GStreamer-free `pipeline.h`**
  - **Where:** [STEP1_SPEC.md] (§12 #4) vs. [STEP1_GST_PIPELINE.md] (§1 lines 13, 31).
  - **What is wrong:** §12 #4 moves `LogFn` to `gst.base`, while `pipeline.h` still defines `LogFn` locally and forbids `<gst/gst.h>`.
  - **Why it matters:** Including a `<gst/gst.h>`-bearing `gst.base` header in `pipeline.h` breaks PIMPL isolation (§12 #3).
  - **Smallest fix:** Place `LogFn` in a `<gst/gst.h>`-free `gst/base/log.h` header included by `pipeline.h`.

- **Parameter-value ownership and unknown-parameter exit code (`1` vs. `2`)**
  - **Where:** [V3_MODULE_GUIDE.md] (§2.2 C23, §11 Neon #3) vs. [STEP1_SPEC.md] (§3 line 66, §6 line 100, §9 line 148, §10 lines 160–164, §11 line 179).
  - **What is wrong:** Guide C23/§11 say `doc.planning` applies parameter values, whereas §6 says it never touches them; meanwhile §9 returns `End::Error` (exit `1`) from `Plan::checkValues`, §11 calls `run_bad_param` a "planning error", and §3/§10 require exit `2`.
  - **Why it matters:** Conflicts on Step-2 template/caps parameters and causes `gps-run` to exit `1` instead of `2` unless `gps-run` checks params before `Engine::run`.
  - **Smallest fix:** Specify that `doc.planning` applies *template* parameters (Step 2) while `gst.pipeline` applies *exposed run-time* `ParamValues`, and have `gps-run` call `Plan::checkValues` before `Engine::run` to return `2`.

## 4. Behaviour Silently Dropped or Changed vs. v2

- **`gps-run` stdout JSON & `dup2(2, 1)` dropped; non-existent `--json` flag added**
  - **Where:** [STEP1_SPEC.md] (§0, §10 lines 160, 166, §11 line 193, §12 #1) vs. [gps-run.cpp], [common.h], and [cli_run_test.py] ([clitest.py]).
  - **What is wrong:** v2 `gps-run` redirects fd 1 to stderr (`dup2(2, 1)`) and *always* writes one JSON line to real stdout (no `--json` flag exists). §10 drops stdout JSON in Step 1 and gates it behind `--json` in Step 2, yet §11/`cli_codes` claims `cli_run_test.py` passes unchanged.
  - **Why it matters:** Breaks every assertion in `cli_run_test.py` in both Step 1 and Step 2 and silently breaks v2 CLI scripts.
  - **Smallest fix:** Keep unconditional 1-line JSON on saved stdout (`dup2(2, 1)`, no `--json`), and bring `json` + `RunResult`/`ErrorReply` `wire` encoding into Step 1 (as Guide §9 originally listed `json`).

- **`.conf` `x`/`y` keys change v2 writer format (or break §5's round-trip test)**
  - **Where:** [STEP1_SPEC.md] (§5 lines 81, 91) vs. [graph.h], [conf.cpp], [graph.cpp], [plan_test.cpp], and [01-live-baseline.conf].
  - **What is wrong:** v2 never reads or writes `x`/`y` (`plan_test.cpp:314`), while `examples/monitoring/*.conf` contain legacy `x`/`y` lines ignored by v2. §5 lists `x`, `y` under `[element:<ad>]` and demands byte-identical round-trip on `examples/monitoring/*.conf`.
  - **Why it matters:** Serializing `x`/`y` changes v2's `.conf` format; not serializing them fails §5's `examples/monitoring/*.conf` round-trip test.
  - **Smallest fix:** Remove `x`, `y` from `doc.conffile` (matching v2) and assert `writeConf(readConf(writeConf(g))) == writeConf(g)` on `examples/monitoring/*.conf`.

- **Inline `[template:<id>]` `.conf` files rejected instead of executed**
  - **Where:** [STEP1_SPEC.md] (§5 line 82, §6 line 103) vs. [graph.h] and [conf.cpp].
  - **What is wrong:** v2 distinguishes inline `[template:<id>]` metadata (elements already present in `.conf`, ignored by engine) from memberless external template references; §6 rejects every `[template:<id>]`.
  - **Why it matters:** Standalone inline-saved v2 `.conf` files fail in Step 1 despite needing no template expansion.
  - **Smallest fix:** Reject only memberless external `[template:<id>]` references in Step 1 `doc.planning`; ignore inline instance metadata.

- **Topology & header checks dropped from `doc.conffile` / `Plan::check()`**
  - **Where:** [STEP1_SPEC.md] (§3 lines 64–65, §5 lines 80–83) vs. [conf.cpp] (`131–132, 195`) and [graph.cpp] ([plan_test.cpp]).
  - **What is wrong:** Drops mandatory `[gstpipestudio]` + `version=1` checks in `doc.conffile`, and drops link-cycle, duplicate Always-sink link, non-empty factory/pad, and duplicate `[expose:*]` name checks in `Plan::check()`.
  - **Why it matters:** Cyclic graphs reach GStreamer, and duplicate Always-sink links change from load error (exit `1`) to runtime `Refused` (exit `3`).
  - **Smallest fix:** Require `[gstpipestudio]`/`version=1` in `doc.conffile` and add cycle, unique Always-sink, non-empty factory/pad, and unique param-name checks to `Plan::check()`.

- **Dynamic-pad polling/end checks, error message format, and `gst_init_check` changed**
  - **Where:** [STEP1_SPEC.md] (§7 line 121, §9 lines 150–154, §10) and [STEP1_GST_PIPELINE.md] (§1) vs. [session.cpp], [builder.cpp], [gst_element_creator.cpp], [gps-run.cpp], and [common.h].
  - **What is wrong:** (a) §9 checks Sometimes pads only on `no-more-pads`, which `LivePipeline` never surfaces as a `BusEvent`, dropping v2's per-tick + post-EOS `failed()`/`checkMissing()`/`freePads()` checks and `missing()` overriding `not-linked` bus errors (`session.cpp:221-235, 275, 285-294`). (b) §7's `"<element>: <text>"` format breaks `cli_run_test.py:51`, which expects `"src.num-buffers: 'abc' is not valid, ..."`. (c) §10 drops `gst_init_check(&argc, &argv)` (`--gst-*` flags + exit `2` on init failure) and makes a 2nd `SIGINT`/`SIGTERM` exit immediately without finishing EOS.
  - **Why it matters:** Misses dynamic pad errors when `no-more-pads` is never emitted, misreports missing pads as `not-linked`, and breaks `cli_run_test.py:51` and `--gst-*` flags.
  - **Smallest fix:** Poll `snapshot()` (`failure`, `missingPads`, `freeSrcPads`) every bus tick and after `checkMissing()` at run end (preferring `missingPads` over bus `Error`); keep `"<elem>.<prop>: ..."` on property errors; run `gst_init_check(&argc, &argv)` exiting `2` on failure.

## 5. Buildability

- **First thing that blocks in listed order:** **Module #6 (`L2 engine.api`, [STEP1_SPEC.md] §1 line 27 & §7 line 111)** cannot compile because `Engine` ([V3_MODULE_GUIDE.md] §5) requires `CapsChoice` from excluded `model.caps` plus six unspecified Step-2/3 types (`FactoryList`, `FactoryInfo`, `Report`, `CancelToken`, `ImportResult`, `ImportOptions`). (Earlier, #2 `gst.base` and #5 `gst.value` also lack C++ header specs in `STEP1_GST_PIPELINE.md`, which only lists their v2 functions in §4.)
- **Downstream test blockers:** #7 `gst.pipeline` tests 2–4, 8, 10, 15, 16 fail to compile if `BinHost`/temp-ends/probes are deferred per §1 line 28; #11 `run_timeout` is blocked by missing `RunOptions` on `Engine::run`; #12 `cli_codes` ([cli_run_test.py]) fails immediately without stdout JSON (`wire`).
- **Smallest fix:** Specify `gst.base` and `gst.value` headers, include `model.caps` (`CapsChoice`) and minimal `json`/`wire` in Step 1, define all `Engine` method types (plus `RunOptions`) in `engine.api`, and build `gst.pipeline` whole in Step 1.

READY-WITH-FIXES
