> Yazan: Neon (gemini-4-neon-high), 2026-12-06. Adım 1 belgesinin parçası; kararlar `step1-engine-core.md` §12'de.

# Specification: `gst.pipeline` (v3, Secret C3, Level 2)

**Job:** Own a live GStreamer pipeline (or attached `GstBin`) built from a `Plan`: elements, Request/Sometimes pads, `pad-added` linking, caps filters, state changes, bus events, EOS, teardown, probes, error/QoS attribution, and temporary ends or ghost pads on free pads.
**Uses (only):** `gst.base`, `gst.value`, `model.plan`, `model.padkey`. **Forbidden:** Qt, `engine.policy`, `engine.metrics`, `engine.api`, `wire`, `gst.registry`, `doc.*`.

---

## 1. Header Sketch & GStreamer Isolation

GStreamer types are kept out of all normal callers via a **two-header split inside `gst.pipeline`**:
- `gst/pipeline/pipeline.h` — pure C++17 PIMPL (`struct Impl;`), zero `<gst/gst.h>` or GLib types. Used by `engine.local`, `gst.parse`, and tests.
- `gst/pipeline/bin_host.h` — opt-in header that includes `<gst/gst.h>` and wraps the same internal `Impl` around a caller-owned `GstBin*`. Architecture governance restricts `#include "gst/pipeline/bin_host.h"` to `gstgpsconf`, generated plugin glue, and `gst.pipeline` tests (not `ship.package` itself — decision 3).

```cpp
// gst/pipeline/pipeline.h – live GStreamer pipeline lifecycle (secret C3; no GStreamer headers).
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <string>
#include <vector>
#include "model/padkey.h"
#include "model/plan.h"
#include "gst/base/log.h"

namespace gps::gst {

// LogFn comes from gst/base/log.h (GStreamer-free header of gst.base, decision 4).

enum class State { Null, Ready, Paused, Playing };
enum class StateReturn { Success, Async, NoPreroll, Failure };
enum class FreePadMode { None, TemporaryEnd, GhostFreeSrc, GhostPorts };

struct GhostPort { std::string ghostName; std::variant<model::SrcPadKey, model::SinkPadKey> pad; };
struct Options {
    FreePadMode freePads = FreePadMode::None;
    std::vector<GhostPort> ghostPorts;                 // used when freePads == GhostPorts (sink & src)
    std::map<std::string, std::string> paramOverrides; // Plan::Param name -> text
    bool enableProbes = false;                         // attach buffer/segment probes + QoS tracking
    std::string name = "gps-pipeline";
};

struct BuildError   { std::string element, message; };
struct LinkRefusal  { model::SrcPadKey src; model::SinkPadKey sink; std::string reason; };  // display text via model.padkey
struct PadSnapshot  {
    std::string element, pad, templateName, presence;
    std::string identity;                              // from model.padkey
    bool isSrc = false, linked = false, temporaryEnd = false, unknownData = false;
    std::string caps, allowedCaps;                     // raw caps strings; gst.value parses if needed
};
struct Snapshot {
    std::optional<BuildError> failure;
    std::vector<std::string> missingPads;              // displayName() of the planned pad, from model.padkey
    std::vector<model::SrcPadKey> freeSrcPads;
    std::vector<LinkRefusal> refusedLinks;
    std::vector<PadSnapshot> pads;
    bool isLive = false, endsHaveCaps = false;
    bool allPlannedLinksConnected = false, allLinkedPadsHaveCaps = false;
};
struct BusEvent {
    enum class Kind { AsyncDone, Eos, Warning, Error, UnknownData, Qos } kind;
    std::string element, message;                      // attributed to Plan element
};
struct RawElementProbe {                               // raw counters only; engine.metrics does math
    std::string element;
    std::uint64_t inBuffers = 0, outBuffers = 0, ageCount = 0, procCycles = 0;
    std::int64_t ageTotalUs = 0, procTotalUs = 0, pendingSinceUs = 0;
    bool hasSrcPad = false, qosUpdated = false, hasQueueLevel = false;
    std::uint64_t qosProcessed = 0, qosDropped = 0, queueLevelNs = 0;
};
struct StateResult { StateReturn ret = StateReturn::Failure; bool isLive = false; };

class LivePipeline {
public:
    struct CreateResult { std::unique_ptr<LivePipeline> pipeline; std::optional<BuildError> error; };
    static CreateResult create(const model::Plan& plan, const Options& opt, LogFn log = {});

    ~LivePipeline();                                   // calls stop()
    LivePipeline(LivePipeline&&) noexcept;
    LivePipeline& operator=(LivePipeline&&) noexcept;
    LivePipeline(const LivePipeline&) = delete;
    LivePipeline& operator=(const LivePipeline&) = delete;

    StateResult setState(State target);
    StateReturn queryState(int timeoutMs = 0) const;
    std::optional<BusEvent> pollBus(int timeoutMs);    // timeoutMs >= 0; nullopt on timeout
    bool sendEos();                                    // returns false if still ASYNC or send fails
    std::optional<std::string> setParam(const std::string& paramName, const std::string& value);
    std::optional<std::string> getParam(const std::string& paramName) const;
    void checkMissing(const std::string& element = "");
    Snapshot snapshot() const;
    std::vector<RawElementProbe> drainProbes();
    void stop();                                       // idempotent: NULL, remove probes, disconnect
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit LivePipeline(std::unique_ptr<Impl> impl);
    friend class BinHost;
};
} // namespace gps::gst
```

```cpp
// gst/pipeline/bin_host.h – native GstBin* attachment (restricted to gstgpsconf & ship.package).
#pragma once
#include <gst/gst.h>
#include "gst/pipeline/pipeline.h"

namespace gps::gst {
class BinHost {                                        // owns signal handlers & probes on caller's GstBin*
public:
    static std::pair<std::unique_ptr<BinHost>, std::optional<BuildError>>
    attach(GstBin* bin, const model::Plan& plan, const Options& opt, LogFn log = {});
    ~BinHost();                                        // disconnects before bin children are disposed
    std::optional<std::string> setParam(const std::string& paramName, const std::string& value);
    std::optional<std::string> getParam(const std::string& paramName) const;
    Snapshot snapshot() const;
private:
    std::unique_ptr<LivePipeline::Impl> impl_;
};
} // namespace gps::gst
```

---

## 2. Contract

- **`create(plan, opt, log)` / `BinHost::attach(bin, plan, opt, log)`**
  - *Pre:* `gst.base` initialized; `bin != nullptr` for `BinHost`; element names unique in `plan`.
  - *Post:* Elements created & added to bin, properties + `paramOverrides` validated and written via `gst.value`, `pad-added`/`no-more-pads` connected, Always & `requestSrc` pads linked (or ended/ghosted per `FreePadMode`), `checkNamedPads()` run, probes attached if `enableProbes`. On error, partially created objects are released and `{nullptr, BuildError}` returned (for `BinHost`, `attach` still leaves `bin` clean and returns `BuildError` so caller fails `NULL->READY`).
  - *Errors:* Missing factory, failed instantiation, invalid property/param/pad-prop (naming element & property), unknown param override, failed `requestSrc`, missing temporary-end factory (`queue`/`typefind`/`fakesink`). Link refusals & missing Always pads are recorded in `Snapshot`, not fatal to `create`.
- **`setState(target)` / `queryState(timeoutMs)`**
  - *Pre:* Called on owner thread; not after `stop()`.
  - *Post:* Updates `isLive` if `NoPreroll` (or `GST_IS_BASE_SRC` live detected at build). `Failure` does *not* tear down — caller drains `pollBus` for the error message.
- **`pollBus(timeoutMs)`**
  - *Pre:* Owner thread; `timeoutMs >= 0`.
  - *Post:* Pops `ERROR | WARNING | EOS | ASYNC_DONE | QOS`. Filters `ASYNC_DONE` to pipeline itself. Converts temp-end `typefind` `ERROR` into `UnknownData` (marks that end). Feeds `QOS` into probe tracker when `enableProbes`. Attributes `element` by walking `GstObject` parents to direct bin child.
- **`sendEos()`**
  - *Pre:* Owner thread. *Post:* Checks `queryState(0) == Async` first; if still `Async`, returns `false` without sending EOS (prevents stall). Otherwise sends `gst_event_new_eos()`.
- **`setParam(name, val)` / `getParam(name)`**
  - *Pre:* Any thread (guarded by internal mutex; refs child element). *Post:* Validates via `gst.value` before writing; returns `nullopt` on success or human-readable error string without mutating the element.
- **`snapshot()` / `checkMissing(element)` / `drainProbes()`**
  - *Thread-safety:* Safe from any thread; synchronizes with `pad-added`/`no-more-pads` via internal `std::recursive_mutex` and lock-free atomics for probe counters. Must be called *before* `stop()`/`setState(Null)` to observe negotiated caps and dynamic pads.
- **`stop()` / `~LivePipeline()` / `~BinHost()`**
  - *Post:* Idempotent. `LivePipeline::stop()` transitions to `Null`, removes all pad probes, disconnects all signal handlers, releases all refs; guaranteed no callback/probe runs after return. `BinHost::~BinHost()` must be invoked from `GObjectClass::dispose` (while bin children still exist).

---

## 3. GStreamer Quirks Handled (v2 Evidence)

1. **Create & add all elements before handling any pad** (`gst_bin_add` consumes floating ref; retain owned ref): [builder.cpp].
2. **Disconnect signals & remove probes while children exist; read pad caps before `GST_STATE_NULL`** (caps and dynamic pads vanish on `NULL`): [builder.cpp], [session.cpp], [session.cpp], [gstgpsconf.cpp].
3. **Reentrant `pad-added` & synchronous duplicate delivery on Request pads**: use `std::recursive_mutex`, `std::deque` for pointer-stable `PadInfo`, and a `padIndex_` dedup map: [builder.h], [builder.cpp].
4. **Snapshot element pad lists under `GST_OBJECT_LOCK` with ref-before-unlock** (preserve creation order): [builder.cpp], [telemetry.cpp].
5. **Request pad numbered fallback `0..63`** when bare template (`sink_%u`) is rejected (e.g., `nvstreammux`), skipping existing static pads: [gst_element_creator.cpp].
5b. **Request sink pads whose link waits for a Sometimes pad are requested at build time, in link order**: those pads arrive in another order each run, and the sink pad's number can matter (`nvstreammux`). Since 2026-12-11.
6. **Set sink pad properties before linking; release Request sink pads on refusal or property error**: [builder.cpp].
7. **Sync child states after dynamic linking (`gst_bin_sync_children_states`) and temp-end attach (`gst_element_sync_state_with_parent`)** so dynamically inserted `capsfilter`/temp-end bins do not stay in `NULL`: [builder.cpp], [builder.cpp].
8. **Temporary end (`queue ! typefind ! fakesink` in sub-bin with ghost sink)**: leak-free rollback if any factory is missing; read negotiated caps from `fakesink` sink pad, `allowedCaps` from src pad; `typefind` bus error marks `unknownData` (non-fatal): [builder.cpp], [builder.cpp], [session.cpp].
9. **Activate `GstGhostPad` (`gst_pad_set_active(ghost, TRUE)`) before `gst_element_add_pad`** for both free src and explicit boundary sink/src ports: [builder.cpp], [moduleplugin.cpp].
10. **Pad with `nullptr` template counts as `Sometimes` named after itself**: [nativepad.h], [nativepad.cpp].
11. **Refused link diagnosis**: `gst_element_link_pads_filtered` returns only `FALSE`; diagnose via `gst_pad_is_linked`, `gst_pad_query_caps`, and `gst_caps_can_intersect` (src/sink and filter): [builder.cpp].
12. **Live detection & `STATE_CHANGE_FAILURE` bus draining**: probe `PAUSED` first for `NO_PREROLL` (+ `gst_base_src_is_live`); still read bus on `FAILURE`; ignore child-bin `ASYNC_DONE`: [session.cpp], [session.cpp], [telemetry.cpp].
13. **Guard EOS against un-prerolled (`ASYNC`) pipeline**: sending EOS while `gst_element_get_state(..., 0) == ASYNC` can block: [session.cpp].
14. **Parent-walk attribution** of bus `ERROR`/`WARNING`/`QOS` from nested internal sub-elements to the top-level `Plan` element: [session.cpp], [telemetry.cpp].
15. **Factory check before make & Always vs. Sometimes missing-pad timing**: `gst_element_factory_find` separates missing plugin from make failure ([gst_element_creator.cpp]); Always pads checked right after build, numbered pads at `no-more-pads` & end; `allPlannedLinksConnected` checks elements with `Sometimes` src templates emitted >=1 pad ([builder.cpp], [builder.cpp]).
16. **Probe segment/clock age & per-reporter QoS deltas**: track `GST_EVENT_SEGMENT` (`GST_FORMAT_TIME`), clamp `now - base - running >= 0`, ignore non-`GST_FORMAT_BUFFERS` or `G_MAXUINT64` QoS stats, diff per `GstObject*` reporter with counter-reset handling: [telemetry.cpp].

---

## 4. v2 Code Excluded (Belongs to Other v3 Modules)

| v2 code (`file:line`) | v3 owner | Why excluded from `gst.pipeline` |
|---|---|---|
| `kPollMs`, `kUnknownGraceMs`, `kEosWaitMs`, `kLiveCapsGraceMs`, `kLiveIdleGraceMs`, default `timeoutMs`, settlement verdicts & `hasUnqueuedMultiSinkFanout` ([session.cpp], [session.cpp], [builder.cpp]) | `engine.policy` (C18) | Policy numbers, validity rules, pure-`Plan` graph checks |
| 250 ms sample cadence, `ageMs`/`processingMs`/`pendingMs`/`dropRatePercent`/`queueMs` math ([session.cpp], [telemetry.cpp]) | `engine.metrics` (C19) | Derived metrics math & sampling schedule |
| `requestPadByName`, `deserializeValue`, `take`/`orEmpty`, `errorText`, `gst_init_check` ([gstcompat.h], [session.cpp]) | `gst.base` (C1) | GLib/GStreamer version shims & `GError` helpers |
| Property type/range/empty/negative/`GstObject` validation, `describeProperty`, `structuresOf`, `cloneSpec` ([gst_element_creator.cpp], [nativeinfo.cpp], [gstgpsconf.cpp]) | `gst.value` (C2) | Text↔typed value, GType names, `GParamSpec` cloning |
| `queryFactoryTraits` (`isSource`) ([gst_element_creator.cpp]) | `gst.registry` (C4) | Registry metadata & source/sink role |
| `padIdentity`/`splitPadIdentity` string syntax ([nativepad.cpp]) | `model.padkey` (C40) | Canonical pad-key representation |
| `update()`/`run()` loops, `CancelToken`, `RunObserver` queue ([session.cpp], [gst_engine.cpp]) | `engine.local` / `engine.api` | Engine orchestration & observer threading |
| `toJson` serialization, `.conf` load, `GPS_PIPELINE_PATH`, `GST_PLUGIN_DEFINE`, CLI signals/stdout ([gstgpsconf.cpp], [common.h]) | `wire`, `doc.conffile`, `gstgpsconf`, `ship.package`, `engine.supervisor` | Wire format, file I/O, plugin registration, process gates |

---

## 5. Contract Test List (Stock GStreamer 1.20)

Step marks (decision 15): **[1]** built in step 1 with `FreePadMode::None`; **[2]** temporary ends, ghost pads, `BinHost`; **[3]** probes.

1. **[1]** **`create_static_chain_and_eos`** — Builds `videotestsrc num-buffers=5 ! videoconvert ! fakesink`, plays to `BusEvent::Eos`, verifies all pads linked and negotiated `video/x-raw` caps before `stop()`.
2. **[2]** **`temporary_end_caps_and_allowed`** — Free src pad on `videotestsrc ! videoconvert` with `FreePadMode::TemporaryEnd`; asserts `endsHaveCaps`, negotiated caps read from temp-end `fakesink`, non-empty `allowedCaps` on src pad, and clean `stop()`.
3. **[2]** **`temporary_end_missing_factory_rollback`** — Removes `typefind` (or `queue`/`fakesink`) from registry (as in [temporary_end_test.cpp]), builds `identity` with `TemporaryEnd`; asserts `BuildError` and zero leaked `GstElement`s via weak refs.
4. **[2]** **`temporary_end_unknown_data`** — `filesrc` reading random bytes with `TemporaryEnd`; asserts `pollBus` emits `BusEvent::UnknownData` (not `Error`) and `snapshot().pads` marks `unknownData == true` with empty caps.
5. **[1]** **`sometimes_pads_dynamic_link_and_capsfilter_sync`** — Generates a tiny WAV/AVI via `videotestsrc`/`audiotestsrc ! wavenc/avimux ! filesink`, then runs `filesrc ! decodebin` linking `src_%u#0` with a caps filter to `fakesink`; asserts `pad-added` links dynamically, inserted `capsfilter` syncs state, and pipeline reaches `Eos`.
6. **[1]** **`sometimes_pad_missing_on_no_more_pads`** — `filesrc` (video-only AVI or WAV) `! decodebin` with planned link on non-existent second `src_%u#1`; asserts `missingPads` populated on `no-more-pads` without waiting for timeout.
7. **[1]** **`always_pad_missing_detected_at_create`** — `videotestsrc` linked from `"nope"` to `fakesink`; asserts `missingPads` contains `src.nope` immediately after `create()`.
8. **[2]** **`request_src_pads_dedup_and_multi_branch`** — `videotestsrc ! tee` (`requestSrc={"src_%u": 2}`) with one branch linked (`queue ! fakesink`) and one free (`TemporaryEnd`); asserts 2 distinct pads (`src_%u#0`, `src_%u#1`), no duplicate pad entries, both have caps.
9. **[1]** **`request_sink_props_and_refusal_release`** — (a) `videotestsrc` x2 `! compositor` (`sink_%u` with caps filter + `xpos=50`), asserts both linked and `xpos` applied before negotiation; (b) `audiotestsrc ! compositor` (`sink_%u`), asserts `refusedLinks` explains caps mismatch and `compositor` retains 0 leaked sink pads.
10. **[2]** **`refused_link_reasons`** — Tests (a) incompatible caps (`audiotestsrc -> videoconvert`), (b) incompatible filter (`videotestsrc -> fakesink` with `audio/x-raw`), (c) unparseable caps string, (d) already-linked sink pad; asserts distinct `LinkRefusal::reason` and free src pad gets temp end.
11. **[1]** **`param_override_and_runtime_set_get`** — `videotestsrc ! filesink` with `Plan::Param` mapped to `num-buffers`; tests valid override, `setParam`/`getParam`, invalid value rejected without mutating element, and unknown param error.
12. **[1]** **`unknown_factory_and_invalid_element_prop`** — Missing factory (`no_such_factory_xyz`) and out-of-range prop (`audiotestsrc volume=5`, `queue max-size-buffers=-1`); asserts `BuildError` names exact element & property.
13. **[1]** **`error_attribution_through_nested_bin`** — `filesrc location=/nonexistent ! decodebin ! fakesink` and failing element inside a bin; asserts `BusEvent::Error` attributes to the top-level `Plan` element name.
14. **[1]** **`live_detection_and_async_eos_guard`** — (a) `udpsrc port=0 ! fakesink`: `setState(Paused)` returns `NoPreroll` and `isLive == true`, `sendEos()` returns `false` while `Async` and does not block; (b) `videotestsrc is-live=true ! fakesink`: after `Playing`, `sendEos()` delivers `BusEvent::Eos`.
15. **[3]** **`probes_raw_counters_age_queue_and_qos`** — `videotestsrc is-live=true num-buffers=30 ! queue ! identity sleep-time=20000 ! fakesink sync=false` with `enableProbes=true`; asserts `drainProbes()` reports exact buffer counts, non-zero `ageTotalUs`/`procTotalUs`/`queueLevelNs`, and per-reporter `GST_FORMAT_BUFFERS` QoS deltas (ignoring `GST_FORMAT_DEFAULT`).
16. **[2]** **`bin_host_ghost_pads_and_dispose`** — Attaches `BinHost` to a `GstBin*` for (a) `GhostFreeSrc` (`videotestsrc ! videoconvert`), asserting active `<elem>_<pad>` ghost src pad links into an outer pipeline to `fakesink`, and (b) `GhostPorts` (`videoconvert ! identity` with explicit sink & src ghost ports), asserting outer `videotestsrc ! bin ! fakesink` runs to EOS and `~BinHost()` cleanly disconnects before `gst_object_unref(bin)`.
17. **[1]** **`repeated_lifecycle_no_leaks`** — Creates, runs, snapshots, and stops multiple different `LivePipeline` instances sequentially in one process; asserts identical snapshots and zero cross-run state leakage.
