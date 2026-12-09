## A. Templates

- **Template file:** A normal `.conf` (`[gstpipestudio]`, `[element:...]`, `[link:...]`, `[expose:...]`, `[template:...]`), named `<safeName>.conf` where chars outside `[A-Za-z0-9_.-]` become `_` (`pipeline/templates/templates.cpp:211`, `pipeline/files/files.h:20-21`). `Graph::revision` holds the template's library revision (`0` for a project, `pipeline/graph/graph.h:92`, `pipeline/graph/graph.cpp:739`).
- **Graph representation:** `Element::group` names its innermost `TemplateInstance::id` (`pipeline/graph/graph.h:40`). `TemplateInstance` stores `id` (`<templateName>#<n>`, `#` replaced by `_` in base, `pipeline/templates/templates.cpp:87-94`), `templateName`, `revision`, `parent`, `params`, `local`, `signature` (`pipeline/graph/graph.h:66-74`).
- **Inline copy vs reference form:**
  - `Graph::Form::Inline` (`Graph::toConf`, `conf::save`): writes every element, link, and `[template:<id>]` with `template`, `revision`, `parent`, `signature`, `local.<member>=<inside>`, `param.<name>=<element>.<property>`, and `next=` (`pipeline/graph/graph.cpp:713,738,777-787`, `pipeline/conf/conf.cpp:89-90,244`).
  - `Graph::Form::Reference` (`conf::write(..., Reference)`, `conf::saveProject`): top-level (`parent.empty()`) unchanged (`!templates::modified`) instances become a single `[template:<id>]` with `template`, `revision`, and `prop.<param>=<value>` (omits `next=`, `parent`, `signature`, `local.*`, `param.*`); internal elements and internal links are omitted, while border-crossing links and `[expose:...]` rewrite ends to `<id>` and `<localMember>.<pad_or_prop>` (`pipeline/conf/conf.cpp:64-92`, `pipeline/graph/graph.cpp:715-776`). Modified or nested instances remain inline (`pipeline/conf/conf.cpp:64-67`, `pipeline/graph/graph.cpp:717,777-787`).
  - `conf::saveProject`: writes `<dir>/templates/<fileName>` atomically via `createAtomic`; if the file already exists with different content (`nextId=0` normalized), that instance is written inline instead of by reference (`pipeline/conf/conf.cpp:248-271`).
  - `conf::read`: a top-level (`parent.empty()`) `[template:<id>]` with no elements/child-instances pointing to it is treated as a reference, resolved via `TemplateSource` and expanded with `templates::placeReference`, applying `prop.<param>` values and rewriting `<id>`/`<member>.<pad_or_prop>` in links and exposes (`pipeline/conf/conf.cpp:173-228`, `pipeline/templates/templates.cpp:213-231`).
- **Parameters (`ExposedParam`):** `name`, `element`, `property` (`pipeline/graph/graph.h:57-61`).
  - Property parameter: reads/writes `Element::props[property]`; empty value erases it (`pipeline/templates/templates.cpp:386-390,410-414`).
  - Caps field parameter: `property` is `"caps.<field>"` (element's own `"caps"` prop if present, else its single outgoing link's `caps`) or `"<srcpad>.caps.<field>"` (that src pad's link `caps`); parsed/serialized via `CapsChoice::fromText`/`toText`, empty value removes the field (`pipeline/templates/templates.cpp:16-42,376-385,392-409`).
- **Local names:** `TemplateInstance::local` maps current element/nested-instance name in `Graph` -> name inside the template (`pipeline/graph/graph.h:72`). Preserved across `insertCopy`, `insertTemplate`, `wrap`, `extract`, `replaceContent`, and `placeReference` so fingerprints and border-crossing links stay stable (`pipeline/templates/templates.cpp:126-133,152,188-189,228-230,245-258,333-335,353`).
- **Revision & signature/fingerprint:**
  - `fingerprint(g, id)`: calls `extract(g, id)`, clears exposed param values (`setParam(..., "")`), clears `name`, `revision`, `nextId`, element `(x, y)`, and nested `revision`/`signature`, then computes 64-bit FNV-1a hex over `content.toConf()` (`pipeline/templates/templates.cpp:44-50,292-302`).
  - `modified(g, id)`: `fingerprint(g, id) != t->signature` (`pipeline/templates/templates.cpp:304-307`).
  - `sync(g, id, revision)`: sets `t->revision = revision` and recomputes `signature` up the `groupOf` chain (`pipeline/templates/templates.cpp:309-314`).
- **Nesting (`parent`):** `TemplateInstance::parent` holds enclosing instance id (`""` at top, `pipeline/graph/graph.h:70`). `chain()` walks `groupOf()` innermost-first (`pipeline/templates/templates.cpp:78-82`); `wrap()` places the new instance inside the deepest shared ancestor (`157-192`); `detach()` reparents direct members/nested instances to `t->parent` (`194-207`); `extract()` promotes direct children's `group`/`parent` to `""` (`264,278`).
- **Search order:** `conf::load(path, out, error, libraries)` searches `<dir of path>/templates/<fileName>`, then each folder in `libraries` in order, recursively calling `conf::load` (`pipeline/conf/conf.cpp:246,273-294`). `gps::templatePath()` parses `GPS_TEMPLATE_PATH` split by `:` (`templatepath.h:11-26`).
- **Error messages:**
  - `conf.cpp` (`"line <N>: <msg>"` via `fail`, `pipeline/conf/conf.cpp:47-50`): `"unclosed section header"` (`106`), `"expected key=value"` (`117`), `"key before the first section"` (`118`), `"unsupported version"` (`132`), `"bad element name '<name>'"` (`138`), `"element without factory"` (`140`), `"link needs src, srcpad, sink and sinkpad"` (`157`), `"expose needs target=element.property"` (`171`), `"template section needs a unique id"` (`174`), `"template section needs a name"` (`176`), `"param needs element.property"` (`188`), `"missing [gstpipestudio] section"` (`195`), `"template <name>: <why>"` with default `"no template folder to look in"` (`206-207`), `"link <src> -> <sink> names a member its template does not have"` (`224`), `"expose '<name>' names a member its template does not have"` (`227`), `"cannot read <path>"` (`276`), `"not found in <dir1>, <dir2>, ..."` (`290`).
  - `Graph::validate` (`pipeline/graph/graph.cpp:172-187`): `"Template instances need unique identities"` (`175`), `"A template instance names a missing parent"` (`177`), `"A template instance cannot be inside itself"` (`178`), `"A template parameter has a missing owner or duplicate name"` (`182`), `"An element names a missing template instance"` (`186`).
- **CLI rules for templated `.conf`:** CLIs (`gps-run.cpp:27`, `gps-update.cpp:18`, `gps-monitor.cpp:15`) pass `gps::templatePath()` as `libraries` to `gps::conf::load`. Because `conf::load` expands references into plain `Graph` elements/links/exposes (`pipeline/conf/conf.cpp:200-228`) and `TemplateInstance` is presentation-only (`pipeline/graph/graph.h:64-65`), no template logic is needed downstream.

## B. `gstgpsconf`

- **Reading confs & env vars:**
  - `pluginInit` registers dependency on `GPS_PIPELINE_PATH` for `*.conf` (`gstgpsconf.cpp:219`), splits `GPS_PIPELINE_PATH` by `G_SEARCHPATH_SEPARATOR_S` (`221-223`), collects `*.conf` (ignoring `".conf"`, `230`), sorts by `(element_name, path)` (`236`), and loads each via `gps::conf::load(..., gps::templatePath())` (`245`).
  - `classInit` loads the `.conf` again from `classData` (file path) via `gps::conf::load(..., gps::templatePath())` (`167`); `instanceInit` checks `klass->loadError` (`200-203`).
- **Building, free src pads, ghost pads:**
  - `instanceInit` runs `gps::Builder(*klass->plan, GST_BIN(self), options, ...)` with `options.ghostPads = true` (`gstgpsconf.cpp:204-209`). On failure, `self->error` stores `builder->failure().message` (`209`), causing `changeState` (`NULL_TO_READY`, `138-145`) to post `GST_ELEMENT_ERROR(CORE, FAILED)` and return `GST_STATE_CHANGE_FAILURE`.
  - In `Builder::onPad` (`gstreamer/build/builder.cpp:209-213`), unlinked src pads when `ghostPads == true` and `temporaryEnds == false` become active `GstGhostPad`s named `<element>_<padName>` added to `bin_`.
  - `disposeConf` deletes `builder` while children exist (`gstgpsconf.cpp:147-152`); `GstBin` provides `GstChildProxy` (`3`).
- **Exposed parameters (`cloneSpec`):**
  - `classInit` skips invalid GLib property names (`validPropertyName`, `gstgpsconf.cpp:23-29`) or names already on `GObjectClass` (`183-186`).
  - `targetSpec` loads the target element's factory/class and looks up `GParamSpec` (`52-65`).
  - `cloneSpec` (`68-88`): creates `G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS` (plus `GST_PARAM_MUTABLE_READY/PAUSED/PLAYING` if target is writable). Clones `BOOLEAN`, `INT`, `UINT`, `INT64`, `UINT64`, `FLOAT`, `DOUBLE`, `STRING`, `ENUM`, `FLAGS` (min/max/default/value_type); anything else (missing target, read-only target, caps, fractions, objects, caps-field params) becomes `g_param_spec_string` with `nullptr` default. Blurb is `"<element>.<property>: <target_blurb>"`.
  - `setProp` serializes `GValue` (string or `gst_value_serialize`) and calls `gps::Builder::writeProperty` (`97-115`). `getProp` reads child property, copying matching `GType` or serializing via `gst_value_serialize` into string (`117-136`).
- **Pad templates:** None registered (`gst_element_class_add_pad_template` is never called).
- **Registration:** `GST_PLUGIN_DEFINE(..., gpsconf, ..., pluginInit, GPS_VERSION, "MIT/X11", "gstpipestudio", ...)` (`270-271`). Each valid `.conf` registers static `GST_TYPE_BIN` subclass `"GstGpsConf_<name>"` (non-alnum/`_`/`-` -> `_`, `239-259`) as element `<name>` at `GST_RANK_NONE` (`260`) with metadata klass `"Generic/Bin"` (`177-179`).
- **Tests:** `tests/plugin/CMakeLists.txt:5-9` (`plugin.gst`) -> `tests/plugin/plugin_test.py`.

## C. Test Coverage & Gaps

- `pipeline/tests/templates_test.cpp:37-56`: `placing` (`insertTemplate`, `members`, `modified`, `validate`, border link).
- `pipeline/tests/templates_test.cpp:58-84`: `parameters` (`paramValue`, `setParam` on property and `caps.width`, clearing caps field, `Names`).
- `pipeline/tests/templates_test.cpp:86-98`: `structureChanges` (deleting member updates `params`, deleting all members removes instance).
- `pipeline/tests/templates_test.cpp:100-138`: `nesting` (`wrap`, `nested`, `chain`, `extract`, `sync` up the chain, `detach`).
- `pipeline/tests/templates_test.cpp:140-156`: `copies` (`GraphFragment::copy`, `insertCopy` preserving sync/params).
- `pipeline/tests/templates_test.cpp:158-176`: `confForm` (inline `toConf`/`conf::read` round-trip, missing instance for `group`, stray `param`).
- `pipeline/tests/templates_test.cpp:178-188`: `replacingKeepsMembership` (`Graph::replace` preserves `group`).
- `pipeline/tests/templates_test.cpp:190-218`: `updatingFromTheLibrary` (`replaceContent` keeps border links and param values).
- `pipeline/tests/templates_test.cpp:221-264`: `references` (`conf::write(Reference)`, `conf::read` with `TemplateSource`, missing template error, modified copy falls back to inline, `fileName`).
- `pipeline/tests/templates_test.cpp:267-309`: `projectFolder` (`conf::saveProject`, `templates/<name>.conf`, older/newer revision fallback to inline, missing `templates/` fails `conf::load`).
- `tests/plugin/plugin_test.py:55-71`: `gst-inspect-1.0` metadata, `Pad Templates: none`, `Pads: none`, `GstChildProxy`, `Generic/Bin`, children, cloned `int`/`enum`/`string`/`uint` properties.
- `tests/plugin/plugin_test.py:73-110`: `gst-launch-1.0` exposed properties, defaults, `src::prop` (`GstChildProxy`), unknown/invalid params and child props.
- `tests/plugin/plugin_test.py:112-129`: dynamic `GPS_PIPELINE_PATH` add/remove rescan, two element instances in one pipeline.
- `tests/plugin/plugin_test.py:130-136`: incomplete `.conf` exposes free src pad as `<element>_<pad>` ghost pad.
- `tests/plugin/plugin_test.py:138-163`: build failure at `NULL->READY`, invalid property in `.conf`, malformed `.conf` skipped, non-`.conf` ignored, unset/partial `GPS_PIPELINE_PATH`.

**Untested behaviours:**
- `GPS_TEMPLATE_PATH` / `gps::templatePath()` (`templatepath.h:11-26`) and `conf::load(..., libraries)` in `gps-run`, `gps-update`, `gps-monitor`, `gstgpsconf`.
- Running/updating/inspecting/loading a templated `.conf` (reference form) in `gps-run`, `gps-update`, `gps-monitor`, and `gstgpsconf`.
- `gstgpsconf` duplicate element name across `GPS_PIPELINE_PATH` folders (`gstgpsconf.cpp:249-251`), invalid/colliding exposed property names (`183-185`), string fallback for non-scalar/caps-field `ExposedParam` (`86,130`), and `getProp` (`117-136`).
- `conf::read` error paths: duplicate/empty template id (`pipeline/conf/conf.cpp:174`), missing template name (`176`), malformed `param.` (`188`), bad link/expose member reference (`224,227`).
- `<srcpad>.caps.<field>` parameter form (`pipeline/templates/templates.cpp:21-41`) and `conf::read` reference with nested templates or `expose` inside a referenced template (`pipeline/conf/conf.cpp:200-228`).
