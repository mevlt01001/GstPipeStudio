### Existing v2 Test Inventory

**`pipeline/tests/`**
- `pipeline/tests/plan_test.cpp:33` `identities` — asserts `padIdentity`/`splitPadIdentity`/`isTemplateName` formatting and parsing (`plan derivation`).
- `pipeline/tests/plan_test.cpp:49` `defaults` — asserts `defaultRequestSrc` defaults to 1 only when `src_%u` is the sole request src pad (`plan derivation`).
- `pipeline/tests/plan_test.cpp:58` `chain` — asserts `addSource`/`addAfter`/`cut`, tracking, and non-reuse of deleted names (`plan derivation`).
- `pipeline/tests/plan_test.cpp:94` `pruning` — asserts `cut`, multi-element `deleteElements` auto-heal, and tracking (`plan derivation`).
- `pipeline/tests/plan_test.cpp:139` `linking` — asserts Always vs Request sink linking, `wouldCycle`, and `levels()` (`pad linking`).
- `pipeline/tests/plan_test.cpp:172` `replacing` — asserts `replace()` swaps downstream element, drops old caps, keeps props (`plan derivation`).
- `pipeline/tests/plan_test.cpp:197` `queues` — asserts `insertQueue`/`removeQueue` preserve link order, caps, and `sinkPadProps` (`plan derivation`).
- `pipeline/tests/plan_test.cpp:249` `requestSources` — asserts `setRequestSrc` count edits, `#0`/`#1` renumbering, and linked-count guard (`pad linking`).
- `pipeline/tests/plan_test.cpp:269` `edits` — asserts `setProps`, `setCaps`, `setSinkPadProps`, and `setExposed` cleanup on delete (`parameters`).
- `pipeline/tests/plan_test.cpp:291` `confRoundTrip` — asserts `toConf`/`conf::read`/`save`/`load` round-trip, escaping, and unknown sections (`conf syntax`).
- `pipeline/tests/plan_test.cpp:342` `fileWrites` — asserts `files::writeAtomic` symlink/mode preservation and `safeName` (`other`).
- `pipeline/tests/plan_test.cpp:369` `confErrors` — asserts `conf::read` rejects bad headers/versions/names/duplicates/cycles/`[expose:]`, allows CRLF (`conf syntax`).
- `pipeline/tests/plan_test.cpp:403` `capsText` — asserts `CapsChoice::toText`/`fromText`, `capsString`, and `mediaOf` formatting (`conf syntax`).
- `pipeline/tests/plan_test.cpp:440` `freeFormAndOopPipeline` — asserts tracked chains, `disconnectLink`, `spliceElement`, auto-heal delete (`plan derivation`).
- `pipeline/tests/pipeline_test.cpp:20` `transactions` — asserts `Editor` execute/undo/redo and rollback on failure/throw (`other`).
- `pipeline/tests/pipeline_test.cpp:50` `invariantsAndFragments` — asserts `executionPlan()` drops untracked nodes; presentation edits keep `executionRevision` (`plan derivation`).
- `pipeline/tests/pipeline_test.cpp:76` `results` — asserts `ExecutionCoordinator` discards stale/superseded/post-destruction results (`other`).
- `pipeline/tests/pipeline_test.cpp:101` `pads` — asserts `Pipeline` derives Request/Sometimes/Always pad lists and `peer()` (`pad linking`).
- `pipeline/tests/pipeline_test.cpp:149` `padRefs` — asserts `PadRef::fromKey`, `linkName()` (`identity` for src, template for Request sink), `srcOf`/`sinkOf` (`pad linking`).
- `pipeline/tests/pipeline_test.cpp:168` `nodeShapes` — asserts `NodeShape` role, `firstFree`, and exact-named Request sink pads without `#0` (`pad linking`).
- `pipeline/tests/pipeline_test.cpp:228` `launchTextHelpers` — asserts `normalizeLaunchText`/`looksLikeLaunchText` (`other`).
- `pipeline/tests/templates_test.cpp:58` `parameters` — asserts `tpl::setParam`/`paramValue` updates property and caps field, empty clears (`parameters`).
- `pipeline/tests/templates_test.cpp:158` `confForm` — asserts template `toConf`/`conf::read` round-trip and rejects stray `group`/`param` (`conf syntax`).
- `pipeline/tests/templates_test.cpp:221` `references` — asserts `conf::write(Reference)`/`conf::read` with template library and missing-template error (`conf syntax`).
- `pipeline/tests/templates_test.cpp:267` `projectFolder` — asserts `saveProject`/`load` resolves local `templates/` folder and revision fallback (`conf syntax`).
- `pipeline/tests/json_test.cpp:9` `main` — asserts JSON escaping/parsing and `wire.h` struct round-trips (`other`).

**`gstreamer/tests/`**
- `gstreamer/tests/property_test.cpp:46` `rejected` (16 cases) — asserts invalid/out-of-range/negative-unsigned/empty/read-only/missing/`GstObject` props fail with `e.<prop>: '<val>' is not valid, ...` (`property values`).
- `gstreamer/tests/property_test.cpp:63` `accepted` (8 cases) — asserts valid float/uint/enum(nick,num,name)/bool/empty-string/signed-neg succeed (`property values`).
- `gstreamer/tests/property_test.cpp:78` `main` — asserts two-element update attributes failure to broken element (`bad`) (`error attribution`).
- `gstreamer/tests/property_test.cpp:88` `main` — asserts failed `GstElementCreator::setProperty` leaves default property value untouched (`property values`).
- `gstreamer/tests/property_test.cpp:102` `main` (3 cases) — asserts invalid `sinkPadProps` fail with `mix.sink_%u::<prop>: ...` (`property values`).
- `gstreamer/tests/run_test.cpp:34,61` `main` — asserts `TelemetrySampler` QoS drop-rate deltas and live age/queue/processing metrics (`other`).
- `gstreamer/tests/run_test.cpp:87` `main` — asserts `gps::run` reaches `eos` using plan property values (`run/stop`).
- `gstreamer/tests/run_test.cpp:95` `main` — asserts `params` override exposed property (`5` frames instead of `1000000`) (`parameters`).
- `gstreamer/tests/run_test.cpp:104` `main` — asserts invalid, empty, and unknown `params` return `error` naming element/prop or param (`parameters`).
- `gstreamer/tests/run_test.cpp:116` `main` — asserts `gps::run` returns `refused` naming free src pad (`run/stop`).
- `gstreamer/tests/run_test.cpp:128` `main` — asserts `gps::run` refuses unlinked runtime Sometimes pad (`pad linking`).
- `gstreamer/tests/run_test.cpp:138` `main` — asserts complete plan with Sometimes pads links and reaches `eos` (`pad linking`).
- `gstreamer/tests/run_test.cpp:149` `main` — asserts runtime `filesrc` error is attributed with `file: ` prefix (`error attribution`).
- `gstreamer/tests/run_test.cpp:158` `main` — asserts missing Sometimes pad returns `error` naming `dm.audio_%u#0` (`error attribution`).
- `gstreamer/tests/run_test.cpp:170,182` `main` — asserts `shouldStop` sends EOS, flushes whole frames to `filesink`, returns `interrupted` (`run/stop`).
- `gstreamer/tests/run_test.cpp:196` `main` — asserts `timeoutMs` stops live pipeline with `timeout` (`run/stop`).
- `gstreamer/tests/run_test.cpp:207` `main` — asserts `toJson(RunResult)` escaping and fields (`other`).
- `gstreamer/tests/update_test.cpp:11` `chain` — asserts `update` attaches temporary ends, reports caps, `complete()` when closed (`pad linking`).
- `gstreamer/tests/update_test.cpp:36` `demux` — asserts `update` discovers, reports, and links Sometimes pads (`pad linking`).
- `gstreamer/tests/update_test.cpp:70` `teeRequestSrc` — asserts `requestSrc` pads, linking `#1`, and `not-linked` error when `0` (`pad linking`).
- `gstreamer/tests/update_test.cpp:100` `compositor` — asserts Request sink pads (`sink_%u`), caps filter, and `sinkPadProps` (`pad linking`).
- `gstreamer/tests/update_test.cpp:127` `freeSecondSink` — asserts free Always sink is `ok`+`complete()` on `cc708overlay`, `timeout` on `compare` (`run/stop`).
- `gstreamer/tests/update_test.cpp:150` `unknownData` — asserts `typefind` error sets `unknownData=true` without blocking healthy branch (`error attribution`).
- `gstreamer/tests/update_test.cpp:178` `wrongLocation` — asserts missing file returns `error` with `errorElement="src"` (`error attribution`).
- `gstreamer/tests/update_test.cpp:189` `padMissing` — asserts missing Sometimes/Always pad returns `pad-missing` before timeout (`error attribution`).
- `gstreamer/tests/update_test.cpp:209` `refusedLink` — asserts caps mismatch, bad caps text, timeout message, and Request sink release (`pad linking`).
- `gstreamer/tests/update_test.cpp:262` `timeoutNoQueue` — asserts unqueued `tee` fan-out times out; queued fan-out succeeds (`run/stop`).
- `gstreamer/tests/update_test.cpp:285` `unknownFactory` — asserts unknown factory returns `error` with `errorElement="x"` (`error attribution`).
- `gstreamer/tests/update_test.cpp:296` `updateTwice` — asserts repeated `update()` leaks no state or pads between plans (`run/stop`).
- `gstreamer/tests/update_test.cpp:316` `liveWaitingForInput` — asserts live `udpsrc` settles `ok` via live grace period (`run/stop`).
- `gstreamer/tests/update_test.cpp:326` `jsonShape` — asserts `toJson(UpdateResult)` contains expected schema keys (`other`).
- `gstreamer/tests/backend_test.cpp:6` `main` — asserts `GstEngine::execute` updates `Pipeline` caps without authoring synthetic capsfilters (`plan derivation`).
- `gstreamer/tests/nvidia_test.cpp:23-87` `main` — asserts `nvstreammux` numbered Request fallback (`sink_0`/`sink_1`), `memory:NVMM` caps, GPU decode (`pad linking`).
- `gstreamer/tests/temporary_end_test.cpp:36` `main` — asserts missing `queue`/`typefind`/`fakesink` fails build and frees temporary objects (`error attribution`).
- `gstreamer/tests/import_test.cpp:13-45` `main` — asserts `importLaunch` -> `toConf()` -> `conf::read` -> `update()` keeps props and `requestSrc` (`conf syntax`).

**Root `tests/`**
- `tests/cli/cli_run_test.py:29-112` `main` — asserts `gps-run` JSON, exit codes (`0` eos, `1` error/timeout/interrupted, `2` usage/unknown param, `3` refused), param overrides (any order), malformed/missing conf, `--timeout-ms`, `SIGINT`/`SIGTERM` EOS flush (`run/stop`, `parameters`, `error attribution`).
- `tests/cli/cli_update_test.py:32-174` `main` — asserts `gps-update` JSON schema, exit `0` on ok/error/pad-missing/refused/timeout/malformed/missing conf, exit `2` usage, `--timeout-ms`, `SIGTERM` <2s cancel, `GST_DEBUG` on stderr (`run/stop`, `error attribution`).
- `tests/deepstream/caps_test.cpp:20` `main` — asserts `CapsChoice` `memory:NVMM` caps survive `conf::load`/`toConf`/`conf::read` (`conf syntax`).
- `tests/deepstream/deepstream_test.py:110-250` `s1,s1b,s2,s4,s4b,s4c,s5,s3` — asserts `gps-update` & `gps-run` on DeepStream pipelines, NVMM caps, numbered Request pads, `s5n` refused caps exit 3 (`pad linking`, `run/stop`).

### Untested `gps-run` / `gps-update` Behaviours
1. `gps-run` / `gps-update` loading reference-form `.conf` files resolved via `gps::templatePath()`.
2. `gps-run` `--timeout-ms` invalid range (`0`, negative, `> kMaxTimeoutMs`), and `Builder` `params` missing-element guard (`builder.cpp:110-114`).
3. `SIGALRM` 2-second forced termination (`common.h:54`) when EOS or `GST_STATE_NULL` stalls after `SIGINT`/`SIGTERM`.
4. `gps-run` stopping while pipeline is `GST_STATE_CHANGE_ASYNC` (`session.cpp:240-244`) and `kEosWaitMs` (1500 ms) expiry when EOS never returns (`session.cpp:251-254`).
5. `gps-run` post-loop `checkMissing()`/`freePads()` (`session.cpp:285-294`) and bus `ERROR` masked by `builder.missing()` (`session.cpp:275`).
6. `gps-run` with `sinkPadProps` and non-DeepStream `gps::run` link/caps refusal in `run_test.cpp` / `cli_run_test.py`.
7. `gps-update` `kLiveIdleGraceMs` (1500 ms) fallback (`session.cpp:111-114`), `PAUSED`/`PLAYING` state-change failure (`session.cpp:66-71`), and `GST_MESSAGE_EOS` during `update()` (`session.cpp:127-130`).
8. `GstEngine::execute` `"cancelled"` status (`gst_engine.cpp:16`) and `ExecutionPlan` validation failure (`gst_engine.cpp:11-12`).
9. `Output` `dup2(2, 1)` isolating plugin `stdout` writes from JSON output (`common.h:21-27`) and `initGst` failure exit 2 (`common.h:69-78`).
10. `Builder` `gst_element_factory_make` returning `nullptr` for a found factory, `gst_bin_add` failure, `requestSrc`/`sinkPad` request failure, missing link target element, and `options_.ghostPads`.
