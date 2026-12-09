# Step 2 Specification Consistency Review

## 1. Secrets

- **Where:** [STEP2_SPEC.md], [L71], §5 ([L132]), §9.2 ([L191-L192]).
  - **What is wrong:** `model.caps` (L0, `DEPS: —`) holds `CapsChoice`, and `doc.templates` (without `gst.value` in `DEPS`) edits caps-field parameters (`eleman.caps.<alan>`, `<srcpad>.caps.<alan>`) in `.conf` caps strings. In v2 ([templates.cpp], [capstext.cpp]), this requires `CapsChoice::fromText`/`toText` to parse/emit GStreamer caps syntax (`(int)`, `(gint64)`, `\ ` quote escaping) and map GType names (`gchararray`, `gint`, `GstFraction`, defaulting new fields to `"gchararray"`).
  - **Why it matters:** Leaks secret C2 ([V3_MODULE_GUIDE.md], [L259]: caps text ↔ typed value and GType names live *only* in `gst.value`), violates C41 ([L92]), and contradicts §9.2's own claim that only `gst.value` produces or interprets GType names.
  - **Smallest fix:** Keep `CapsChoice` abstract in `model.caps` (typed enum, no GType names or caps syntax) and move `CapsChoice` ↔ caps-text conversion into `gst.value` (adding `gst.value` to `doc.templates`'s `DEPS`).

- **Where:** [STEP2_SPEC.md], §7 ([L162-L168]).
  - **What is wrong:** §7 assigns `GST_RANK_NONE`, `Generic/Bin`, `NULL->READY` error failure, and calling `gst.value::cloneSpec` (`GParamSpec*` in [value.h]) to the `gstgpsconf` gate.
  - **Why it matters:** Leaks GStreamer types (`GParamSpec*`, `GstBin`, `GstPlugin`) and C1/C3 `GObjectClass`/`GstBin` rules outside `gst.*` into a gate (violating [V3_MODULE_GUIDE.md] rule 5 and failing [check_uses.py]).
  - **Smallest fix:** Have `gst.pipeline::BinHost` own `GstBin` subclass registration, `NULL->READY` handling, and internal `gst.value::cloneSpec` calls (`gst.pipeline` already uses `gst.value`), leaving `gstgpsconf` a thin env-scanning plugin entry.

- **Where:** [STEP2_SPEC.md], §2 ([L62], [L65], [L68]).
  - **What is wrong:** `Catalog::caps(text)` parses/normalizes caps text without touching `GstRegistry` (C2, `gst.value`), yet §2 routes `engine.local`'s `Catalog` calls to `gst.registry` (C4) while omitting `caps` from `gst.registry` (L65) and omitting `gst.value` from `engine.local`'s `DEPS` (L68).
  - **Why it matters:** Either `gst.registry` absorbs C2 caps-parsing rules, or `engine.local` cannot call `gst.value` (`structures(GstCaps*)` also exposes `GstCaps*`, which `engine.local` cannot include).
  - **Smallest fix:** Expose a GStreamer-free `parseCaps(text)` face from `gst.value` and add `gst.value` to `engine.local`'s `DEPS`.

- **Where:** [STEP2_SPEC.md], [L70-L71], §5 ([L134-L136]), §9.1 ([L187-L190]).
  - **What is wrong:** `doc.templates` mixes C22 (in-memory template placement/params) with filename sanitization (C9 `safeName` in v2 [files.h]) and filesystem folder search order; `nvidia` (C12) mixes `"nv"`/`"deepstream"` prefix matching with Step 4's DeepStream SDK/NVMM/driver secret ([V3_MODULE_GUIDE.md]).
  - **Why it matters:** Duplicates `safeName` outside `os.files` and couples every Qt-free engine build (`gst.registry -> nvidia`) to Step 4's DeepStream SDK module.
  - **Smallest fix:** Keep `safeName` in `os.files` (wire directory lookup via `os.files` + `doc.templates` or gate), and ensure `nvidia` keeps DeepStream SDK/driver dependencies out of its L0 badge function (or split `nvidia.badge`).

## 2. Uses & Levels

- **Where:** [STEP2_SPEC.md], [L66], §3.1 ([L91]).
  - **What is wrong:** `gst.pipeline::pads()` returns `vector<PadReport>` (L91), `PadReport` lives in `engine.api` (L66), and `engine.api` is absent from `gst.pipeline`'s `DEPS` (L63).
  - **Why it matters:** Fails compilation/`check_uses.py`; adding `engine.api` to `gst.pipeline` would wrongly couple low-level GStreamer plumbing (statically linked by `ship.package` in Step 5, [V3_MODULE_GUIDE.md]) to `Catalog`/`Runner`/`model.catalog`.
  - **Smallest fix:** Return `gst::PadState` (using `model.caps::CapsStructure`) from `gst.pipeline::pads()` and map it to `engine::PadReport` in `engine.local` (or place `PadReport` in `model.caps`).

- **Where:** [STEP2_SPEC.md], [L60-L65] vs [V3_MODULE_GUIDE.md].
  - **What is wrong:** `model.catalog` uses `model.caps` (L0) → **L1**; `gst.value` using `model.catalog` (L1) jumps from **L1** to **L2**, pushing `gst.pipeline` and `gst.registry` from **L2** to **L3** (and Step 3's `gst.parse` to **L4**, `engine.local` to **L5**).
  - **Why it matters:** Breaks the level hierarchy in [V3_MODULE_GUIDE.md].
  - **Smallest fix:** Put `PropertyInfo` in a L0 module (no `model.caps` dep) so `gst.value` stays L1, or recompute and update Guide §6 levels through Step 3.

- **Where:** [STEP2_SPEC.md], [L69-L72], [L74] vs [check_uses.py].
  - **What is wrong:** Direct includes are checked non-transitively by `check_uses.py`, and five rows omit used modules: (1) `doc.planning` omits `doc.conffile` (needed in §5 L130 to parse `TemplateSource` `.conf` text; required by [V3_MODULE_GUIDE.md]); (2) `doc.templates` omits `model.padkey` ([graph.h] uses `SrcPadKey` and [padkey.h] forbids splitting `#`/`.` elsewhere) and `os.files` (leaving `os.files` at L70 unused in 2c); (3) `engine.api` omits `model.caps` (`CapsStructure` in `PadReport`/`CapsResult`); (4) `wire` omits `model.catalog`, `model.caps`, `model.plan`, `model.padkey` (plus `CompatibleFactories` serializer for `gps-inspect compatible`); (5) `kapılar` (L74) writes `—` for `DEPS`, though `check_uses.py` checks `gps_program` `DEPS`.
  - **Why it matters:** `architecture.uses` CTest fails immediately.
  - **Smallest fix:** Declare those direct `DEPS` explicitly in §2 (all are lower-level; zero cycles).

## 3. Contradictions

- **Where:** [STEP2_SPEC.md], [L115], §6 ([L143], [L154]) vs [neon-step2-supervisor.md], [L73-L110].
  - **What is wrong:** §6 adopts Neon's spec, but Neon's `SupervisorEngine` and wire protocol omit `version()`, `caps()`, and any `refresh` op; take `compatible(const CapsChoice&)` and `validate(plan, cancel)` (instead of `compatible(const string&)` and `validate(plan, ValidateOptions, cancel)`); return bare types instead of `std::variant<..., string>`; and return `Report` statuses `Cancelled`/`Crashed`/`Hung` (L96, L109) whereas §3.4/§6 allow only `ok|error|timeout|pad-missing`.
  - **Why it matters:** `SupervisorEngine` and `gps-engine-worker` cannot compile against §1's `Engine` or agree on wire frames and crash/cancel statuses.
  - **Smallest fix:** Override Neon §1–§3 in `STEP2_SPEC.md` §6 with §1's exact signatures, add `version`/`caps`/`ValidateOptions` to worker JSON ops, and map crash/hang/cancel to `status="error"` with distinct messages.

- **Where:** [STEP2_SPEC.md], [L147-L150], [L187-L190] vs [V3_MODULE_GUIDE.md], [L209-L216], [L231], [L246-L248].
  - **What is wrong:** Three unacknowledged Guide deviations: (1) §9.1 claims Guide §3 is preserved, while Guide §3/§8 explicitly ban any `"nv"` prefix rule in registry/engine and §9 puts `nvidia` in Step 4; (2) §6 cites Guide §7's "three lifetimes" while changing `run` to a 4th lifetime (per-`RunHandle` worker); (3) Guide §9 Step 2 lists `os.places`, which Step 2 drops silently.
  - **Why it matters:** Violates [V3_MODULE_GUIDE.md] rule 4 (guide and code stay in sync).
  - **Smallest fix:** Record all three as explicit Guide §3/§6/§7/§8/§9 updates in `STEP2_SPEC.md` §10.

- **Where:** [STEP2_SPEC.md] vs [CMakeLists.txt], [module.cmake], [check_uses.py].
  - **What is wrong:** `V3_CODE` builds non-PIC `STATIC` archives (`CMAKE_POSITION_INDEPENDENT_CODE` unset), provides no `MODULE`/`SHARED` CMake helper for `libgstgpsconf.so`, and `check_uses.py` only parses `gps_(?:module|program)` while banning `<gst/...>` outside `GST_FACES`.
  - **Why it matters:** `libgstgpsconf.so` cannot link static v3 modules on Linux or pass `check_uses.py`.
  - **Smallest fix:** Enable `CMAKE_POSITION_INDEPENDENT_CODE ON` in `V3_CODE/CMakeLists.txt` and add `gps_plugin` + `GST_FACES`/plugin rules to `module.cmake` and `check_uses.py`.

## 4. Compatibility with Unchanged v2 Tests

- **Where:** [STEP2_SPEC.md], §3.1 ([L85]), §3.3 ([L109]) vs [cli_update_test.py], [L90-L95], [L123-L147].
  - **What is wrong:** (1) `Runner::validate` has no `LogFn`/observer parameter, so `LivePipeline` drops logs ([pipeline.cpp]), failing `cli_update_test.py:57` (`"PLAYING" in err and "temporary end" in err`); (2) `cli_update_test.py:123-124` spawns *both* `gps-update` and `gps-run` from one `sys.argv[1]` folder, whereas `V3_CODE` places each gate in `build/gates/<name>/` ([gates/gps-run/CMakeLists.txt]); (3) §3.1 attaches `TemporaryEnd` only to unlinked ("boş") src pads, omitting link-refused src pads ([builder.cpp]), which turns `cli_update_test.py:90-95` into a `not-linked` `"error"`; and §3.3 truncates the cancel message whose `"asked to stop"` tail is asserted at `cli_update_test.py:147` ([session.cpp]).
  - **Why it matters:** `cli_update_test.py` fails on stderr logs, `FileNotFoundError` for `gps-run`, refused-link status, and SIGTERM text.
  - **Smallest fix:** Add `LogFn` to `ValidateOptions`, set shared `CMAKE_RUNTIME_OUTPUT_DIRECTORY`, attach `TemporaryEnd` on `Link::Refused`, and keep v2's full cancel string.

- **Where:** [STEP2_SPEC.md] (§7) vs [plugin_test.py], [L71], [L74-L93], [L113-L123], [L134].
  - **What is wrong:** §7 drops three v2 behaviours: (1) `gst_plugin_add_dependency_simple` on `GPS_PIPELINE_PATH` ([gstgpsconf.cpp]), without which cached `GST_REGISTRY` misses added/removed `.conf` files (`plugin_test.py:115,123`); (2) element `longname` metadata from `Graph::Header::name` ([gstgpsconf.cpp]), which `doc::planOf` strips ([planning.h]), failing `plugin_test.py:71` (`"demo: t"`); (3) building children + ghost pads inside `instanceInit` (in `NULL` state) and forwarding `set_property`/`get_property` post-creation ([gstgpsconf.cpp], [L206-L209]), required by `gst-inspect-1.0` (`plugin_test.py:64,134`) and `gst-launch-1.0` (`plugin_test.py:74-93`).
  - **Why it matters:** `plugin_test.py` fails on inspection metadata, ghost pads, property setting, and dynamic rescan.
  - **Smallest fix:** Specify `gst_plugin_add_dependency_simple`, pass `Graph::Header::name` to `BinHost`, build in `instanceInit`, and support live property read/write on `BinHost`.

## 5. Sub-Step Buildability (2a..2e)

- **Can 2a..2e be built in order with nothing from a later sub-step?** **No.**
- **First blocker (in 2a):** [STEP2_SPEC.md] defines `class Engine : public Catalog, public Runner` while deferring `model.catalog` ([L60]) and `gst.registry` ([L65]) to **2b**. In **2a**, `Catalog` references `FactoryList`/`FactoryInfo` from non-existent `model.catalog`, and `LocalEngine : public Engine` ([local.h]) is uninstantiable without `gst.registry`. Even if `Catalog` is withheld until **2b**, **2a** still fails because `engine.api` ([L66]) lists `model.catalog` (**2b**) instead of `model.caps` (**2a**, needed for `PadReport::allowedStructures`) and `gst.pipeline::pads()` ([L91]) uses `PadReport` without `engine.api`.
- **Smallest fix:** In **2a**, introduce only `Runner` (`Engine : public Runner`), `Report`/`PadReport` (`engine.api -> model.plan, model.caps`), and `gst::PadState`; add `model.catalog`, `gst.registry`, and `Catalog` together in **2b**.

## 6. Open Question (§9.4: Does `refresh()` Belong on `Catalog`?)

Yes, `refresh()` belongs on `Catalog` in `engine.api`—not as a concrete-only method on `SupervisorEngine` ([neon-step2-supervisor.md])—because `doc.library` (L4) and `forge.workshop` (L5) use the engine exclusively through `engine.api` (L2) ([V3_MODULE_GUIDE.md]) and `doc.library` at L4 cannot depend on `engine.supervisor` at L4 without violating DIP and raising its level. In `LocalEngine`, `refresh()` calls `gst_update_registry()` so newly installed `.so` files become visible; in `SupervisorEngine`, `refresh()` must retire **both** the long-lived registry worker and the idle `validate` worker, because `Runner::validate` in a reused worker holds the same stale in-memory `GstRegistry` and `dlopen`ed plugin code (reloading an *already-loaded* `.so` is a process-isolation guarantee of `SupervisorEngine`, just like killing a hung element in [V3_MODULE_GUIDE.md]). However, because nothing in Step 2 installs plugins at runtime (Forge arrives in Step 4 and `doc.library` in Step 6), keeping `refresh()` in Step 2 requires adding a contract test in 2b/2d that drops a new plugin into `GST_PLUGIN_PATH_1_0` and verifies both `factories()` and `validate()` see it after `refresh()`—otherwise defer `refresh()` to Step 4 per §10 #9.

Verdict: READY-WITH-FIXES
