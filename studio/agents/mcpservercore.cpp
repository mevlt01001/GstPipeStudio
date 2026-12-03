// mcpservercore.cpp – see mcpservercore.h.
#include "mcpservercore.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <utility>

#include "buildinfo.h"
#include "builtin_tools.h"
#include "mcpaudit.h"
#include "mcp_tool_helpers.h"

namespace {

constexpr const char* kDriverManualText = R"(# GstPipeStudio — Driver Manual for AI Agents

GstPipeStudio designs, validates, observes and compiles real-time GStreamer / NVIDIA DeepStream pipelines. You drive it
through the `gps-mcp` tools below. Read this manual once per session; call `get_studio_manual` to read it again.

## 1. Which document you work on
- **The studio window is open:** every call works on the document in its front tab, live. The user sees each change on
  the canvas, and each `edit_pipeline` is one step they can undo.
- **No window is open:** `gps-mcp` keeps its own document, in memory, for this session.
- Every request and answer is written to the audit log (`mcp/mcp_audit.jsonl` in the studio's state folder). Nothing
  you do is silent.

## 2. Rules
1. **Look before you name.** Never guess a factory, pad or property name. Find factories with `search_elements`, read
   their pads and properties with `inspect_element`, read the current document with `get_pipeline_state`.
2. **Ask before you build** when it matters: media type, resolution and frame rate, CPU or NVIDIA (`memory:NVMM`), the
   network transport, and which values a host application must change at run time.
3. **One change, one batch.** Put every change of one step into a single `edit_pipeline` call: it is one undo step.
4. **Always validate.** After every `edit_pipeline`, call `validate_pipeline`. Report success only when its `status` is
   not an error, `complete` is true, and no diagnostic has `isError: true`.
5. **Stay in scope.** GstPipeStudio builds the streaming engine, its custom elements and the compiled `.so`. It does not
   build end-user applications or train models: for an end-user UI, export the `.so` with exposed parameters and hand
   over `generate_host_integration_prompt`.

## 3. The loop
Inspect (`get_pipeline_state`, `search_elements`, `inspect_element`, `list_custom_plugins`) → plan → mutate
(`edit_pipeline`) → validate (`validate_pipeline`) → observe (`probe_pipeline_metrics`) → export (`export_pipeline_so`,
`generate_host_integration_prompt`). Repeat mutate and validate until validation is clean.

## 4. Tools

### Reading
| Tool | Arguments | Returns |
|---|---|---|
| `get_studio_manual` | — | this manual |
| `get_pipeline_state` | — | `graph` (elements with `name`, `factory`, `props`, `x`, `y`, `pads`; links; `exposed` parameters) and the last validation |
| `search_elements` | `query`, `role` (`source`/`filter`/`sink`), `caps`, `limit` (all optional) | factories installed on this machine |
| `inspect_element` | `factory` | its pad templates (name, direction, presence, caps) and its properties |
| `list_custom_plugins` | — | the user's custom elements: `id`, `title`, `status`, `sourcePath`, `publishedModule` |

### Changing the document: `edit_pipeline`
Argument `operations`: a list run in order as one undoable transaction. If one operation fails, nothing changes and the
error names it (`op[i] …`). Element names are made by the studio (`videotestsrc0`, …): give an element an `id` and use
that id in later operations of the same call; the answer's `created` lists the real names.

| Operation | Fields | Does |
|---|---|---|
| `clear` | — | empties the document |
| `add_element` | `factory`; optional `id`, `props` {name: value}, `x`, `y` | adds an element; without `x`/`y` it is placed off the others |
| `remove_element` | `element`; optional `autoHeal` (default true) | removes it; `autoHeal` links its neighbours together |
| `set_property` | `element` and either `property` + `value`, or `properties` {name: value} | sets properties; `null` returns one to its default |
| `connect` | `src`, `sink`; optional `srcPad` (default `src`), `sinkPad` (default `sink`), `caps` | links two pads; use the exact pad names `inspect_element` gave, e.g. `sink_%u` for request pads |
| `disconnect` | `src`; optional `srcPad` | removes the link leaving that pad |
| `set_link_caps` | `src`, `caps`; optional `srcPad` | pins the caps of a link, e.g. `video/x-raw,format=RGBA,width=1280` |
| `expose_param` | `name`, `element`, `property` | makes a property a run-time parameter of the exported `.so` (`setParam`/`getParam`) |
| `add_gst_launch` | `description` | adds a `gst-launch-1.0` description as elements (`videotestsrc ! videoconvert ! fakesink`); applied after the batch |
| `auto_align` | — | lays the canvas out once the batch is in |

Example:
```json
{"operations": [
  {"op": "add_element", "id": "src", "factory": "videotestsrc", "props": {"is-live": true, "pattern": "ball"}},
  {"op": "add_element", "id": "conv", "factory": "videoconvert"},
  {"op": "add_element", "id": "sink", "factory": "autovideosink"},
  {"op": "connect", "src": "src", "sink": "conv"},
  {"op": "connect", "src": "conv", "sink": "sink", "caps": "video/x-raw,width=1280,height=720"},
  {"op": "expose_param", "name": "pattern", "element": "src", "property": "pattern"},
  {"op": "auto_align"}
]}
```

### Checking and observing
| Tool | Arguments | Returns |
|---|---|---|
| `validate_pipeline` | — | `status`, `message`, `errorElement`, `complete`, `diagnostics` [{`element`, `pad`, `message`, `isError`}], `pads` [{`element`, `pad`, `caps`, `allowed`, `linked`, `presence`}], `missing` (dynamic pads that never appeared), `refused` (links GStreamer refused) |
| `probe_pipeline_metrics` | `durationMs` (200–15000, default 1500) | per-element `processingMs`, `queueMs`, `pendingMs`, `dropRatePercent`, `ageMs`, buffer and QoS counts |

Reading a failed validation: a caps mismatch shows as a pad whose `caps` is outside its `allowed`; insert
`videoconvert`, `audioconvert`, `audioresample` or `nvvideoconvert` (between `video/x-raw` and
`video/x-raw(memory:NVMM)`), or pin the caps with `set_link_caps`. DeepStream: keep `memory:NVMM` from `nvstreammux`
(set `batch-size`, `width`, `height`) through `nvinfer` to `nvdsosd`.

### Custom elements (ElementSDK, C++17)
| Tool | Arguments | Does |
|---|---|---|
| `scaffold_custom_plugin` | `spec` (PluginSpec JSON, see `gps://guide/element-sdk`) | creates the plugin's sources |
| `update_custom_plugin_code` | `id`, `source` | replaces its C++ source |
| `build_custom_plugin` | `id` | compiles it; the answer carries the compiler's diagnostics. Once built, its factory can be added with `add_element` |

### Export
| Tool | Arguments | Does |
|---|---|---|
| `export_pipeline_so` | `moduleName`, `outputDir`; optional `version`, `description` | compiles the document into a `.so`: a C/C++ host module and a GStreamer plugin; answers `soPath`, `integrationDocPath`, `exampleHostPath` |
| `generate_host_integration_prompt` | `moduleName`; optional `targetAudience`, `extraNotes` | the hand-off text for the team that embeds the `.so` |

## 5. Resources and prompts
- Resources: `gps://guide/driver-manual` (this text), `gps://guide/element-sdk`, `gps://guide/runtime-sdk`,
  `gps://workspace/active-pipeline`, `gps://workspace/custom-plugins`.
- Prompts: `architect_pipeline` (`goal`), `create_custom_element` (`name`, `purpose`), `host_ui_integration_handoff`
  (`moduleName`, `targetAudience`).
)";

constexpr const char* kElementSdkGuideText = R"(# GstPipeStudio ElementSDK Guide
Custom elements are C++17 `GstElement` plugins built against `element_sdk/` using `PluginSpec` JSON:
- `id`: lowercase factory name (e.g., `myfilter`)
- `archetype`: `Auto | VideoFilter | AudioFilter | Transform | Source | Sink | GeneralElement`
- `ports`: `[{name, direction: Sink|Src, presence: Always|Request|Sometimes, capsPreset: VideoRaw|VideoNvmm|AudioRaw|ByteStream|CustomMime|Any, capsDetail, inputMode: Direct|Mailbox|BoundedQueue, mailboxDefault, queueCapacity, overflowPolicy}]`
- `properties`: `[{name, nick, blurb, type: Bool|Int|UInt|Int64|UInt64|Float|Double|String, defaultValue, minValue, maxValue, mutability: Null|Ready|Paused|Playing, controllable}]`
- `coordination`: `Independent | AllReady | PtsWindow`, `toleranceMs`, `live`, `clockSync`
Use `scaffold_custom_plugin` -> `update_custom_plugin_code` -> `build_custom_plugin`.
)";

constexpr const char* kRuntimeSdkGuideText = R"(# GstPipeStudio RuntimeSDK Guide
`export_pipeline_so` compiles the active pipeline into a dual-personality `.so`:
1. **C/C++ Host Module (`gps_pipeline_get_module_v1`):** Loaded via `gps::runtime::Pipeline` (`runtime_sdk/`):
   - `open(soPath, config)`, `start()`, `pause()`, `stop()`
   - `setParam(name, value)` / `getParam(name)` for every `[expose:<name>]` parameter
   - `pushFrame(...)` / `setFrameCallback(...)` for `appsrc`/`appsink` boundaries
   - `metrics()` for lock-free per-element latency & drop telemetry
2. **Native GstBin Plugin:** Usable directly inside `gst-launch-1.0` or GStreamer pipelines.
)";

QJsonObject jsonRpcResult(const QJsonValue& id, const QJsonObject& result) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
}

QJsonObject jsonRpcError(const QJsonValue& id, int code, const QString& message) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", QJsonObject{{"code", code}, {"message", message}}}};
}

}  // namespace

McpServerCore::McpServerCore(AgentServices services, McpAuditLogger& audit, bool headless, QObject* parent)
    : QObject(parent), services_(std::move(services)), audit_(audit), headless_(headless) {
    registerBuiltinMcpTools(tools_, QString::fromUtf8(kDriverManualText));
}

McpServerCore::~McpServerCore() = default;

bool McpServerCore::registerTool(std::unique_ptr<IMcpTool> tool) {
    if (!tool) return false;
    const std::string id = tool->name().toStdString();
    return tools_.registerItem(id, std::move(tool));
}

McpDocument* McpServerCore::ensureHeadlessController() {
    if (!ownedController_ && services_.newDocument) ownedController_ = services_.newDocument();
    return ownedController_.get();
}

bool McpServerCore::tryForwardToLiveGui(const QString& method, const QJsonObject& params, QJsonObject* resultOut,
                                        QString* errorOut) {
    if (headless_) return false;
    const QString sock = audit_.socketPath();
    if (!QFileInfo::exists(sock)) return false;

    QLocalSocket socket;
    socket.connectToServer(sock);
    if (!socket.waitForConnected(400)) return false;

    const QJsonObject envelope{
        {"method", method},
        {"params", params},
        {"clientName", clientName_},
        {"clientVersion", clientVersion_},
    };
    socket.write(QJsonDocument(envelope).toJson(QJsonDocument::Compact) + '\n');
    socket.flush();

    int timeoutMs = 35000;
    if (method == "tools/call") {
        const QString tool = params.value("name").toString();
        if (tool == "build_custom_plugin" || tool == "export_pipeline_so" || tool == "probe_pipeline_metrics") {
            timeoutMs = 90000;
        }
    }

    QByteArray line;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (!socket.waitForReadyRead(1000)) {
            if (socket.state() == QLocalSocket::UnconnectedState) break;
            continue;
        }
        line.append(socket.readAll());
        const int nl = line.indexOf('\n');
        if (nl >= 0) {
            line = line.left(nl).trimmed();
            break;
        }
    }
    if (line.isEmpty()) {
        if (errorOut) *errorOut = "Timed out waiting for live GUI bridge response";
        return true;
    }

    const QJsonObject reply = QJsonDocument::fromJson(line).object();
    if (!reply.value("ok").toBool(false)) {
        if (errorOut) *errorOut = reply.value("error").toString("Live GUI bridge error");
    }
    if (resultOut) *resultOut = reply.value("result").toObject();
    return true;
}

std::optional<QJsonObject> McpServerCore::handleMessage(const QJsonObject& request) {
    const QString method = request.value("method").toString();
    const QJsonValue id = request.value("id");
    const bool hasId = request.contains("id") && !id.isNull();
    const QJsonObject params = request.value("params").toObject();

    if (method == "notifications/initialized" || !hasId) {
        return std::nullopt;
    }

    QElapsedTimer timer;
    timer.start();

    QJsonObject response;
    QString mode = "local";
    QString target;
    bool ok = true;
    QString errSummary;

    if (method == "initialize") {
        response = jsonRpcResult(id, handleInitialize(params));
    } else if (method == "ping") {
        response = jsonRpcResult(id, QJsonObject{});
    } else if (method == "resources/list") {
        response = jsonRpcResult(id, handleResourcesList());
    } else if (method == "prompts/list") {
        response = jsonRpcResult(id, handlePromptsList());
    } else if (method == "tools/list") {
        response = jsonRpcResult(id, handleToolsList());
    } else if (method == "resources/read" || method == "tools/call" || method == "prompts/get") {
        target = method == "tools/call"   ? params.value("name").toString()
               : method == "prompts/get"  ? params.value("name").toString()
                                          : params.value("uri").toString();
        QJsonObject result;
        bool forwarded = false;
        if (method == "tools/call" || (method == "resources/read" && target.startsWith("gps://workspace/"))) {
            forwarded = tryForwardToLiveGui(method, params, &result, &errSummary);
        }
        if (forwarded) {
            mode = "live-gui";
            ok = errSummary.isEmpty() && !result.value("isError").toBool(false);
            if (result.isEmpty() && !errSummary.isEmpty())
                response = jsonRpcError(id, -32000, errSummary);
            else
                response = jsonRpcResult(id, result);
        } else {
            mode = headless_ ? "headless" : "local-fallback";
            result = executeLocalRequest(ensureHeadlessController(), method, params, &ok, &errSummary);
            if (!ok && result.isEmpty())
                response = jsonRpcError(id, -32602, errSummary);
            else
                response = jsonRpcResult(id, result);
        }
    } else {
        ok = false;
        errSummary = QString("Method not found: %1").arg(method);
        response = jsonRpcError(id, -32601, errSummary);
    }

    const bool mustAudit = (method == "initialize" || method == "tools/call" || method == "resources/read" ||
                            method == "prompts/get");
    if (mustAudit) {
        McpAuditEntry entry;
        entry.clientName = clientName_;
        entry.clientVersion = clientVersion_;
        entry.mode = mode;
        entry.method = method;
        entry.toolOrResource = target;
        entry.requestJson = QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact));
        entry.responseJson = QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact));
        entry.durationMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
        entry.ok = ok;
        entry.errorSummary = errSummary;
        audit_.record(std::move(entry));
    }

    return response;
}

QJsonObject McpServerCore::executeLocalRequest(McpDocument* controller, const QString& method, const QJsonObject& params,
                                                bool* ok, QString* errorSummary) {
    bool localOk = true;
    QString localErr;
    QJsonObject res;

    if (method == "resources/read")
        res = handleResourcesRead(controller, params, &localOk, &localErr);
    else if (method == "prompts/get")
        res = handlePromptsGet(params, &localOk, &localErr);
    else if (method == "tools/call")
        res = handleToolsCall(controller, params, &localOk, &localErr);
    else {
        localOk = false;
        localErr = QString("Unsupported local request: %1").arg(method);
    }

    if (ok) *ok = localOk;
    if (errorSummary) *errorSummary = localErr;
    return res;
}

QJsonObject McpServerCore::handleInitialize(const QJsonObject& params) {
    const QJsonObject clientInfo = params.value("clientInfo").toObject();
    clientName_ = clientInfo.value("name").toString("unknown");
    clientVersion_ = clientInfo.value("version").toString();

    QString version = params.value("protocolVersion").toString();
    if (version != "2024-11-05" && version != "2025-03-26") version = "2025-03-26";

    return {
        {"protocolVersion", version},
        {"capabilities", QJsonObject{{"tools", QJsonObject{}}, {"resources", QJsonObject{}}, {"prompts", QJsonObject{}}}},
        {"serverInfo", QJsonObject{{"name", "gps-mcp"}, {"version", BuildInfo::version()}}},
        {"instructions", QString::fromUtf8(kDriverManualText)},
    };
}

QJsonObject McpServerCore::handleResourcesList() {
    return {
        {"resources", QJsonArray{
            QJsonObject{{"uri", "gps://guide/driver-manual"}, {"name", "Driver Manual"}, {"mimeType", "text/markdown"}},
            QJsonObject{{"uri", "gps://guide/element-sdk"}, {"name", "ElementSDK Guide"}, {"mimeType", "text/markdown"}},
            QJsonObject{{"uri", "gps://guide/runtime-sdk"}, {"name", "RuntimeSDK Guide"}, {"mimeType", "text/markdown"}},
            QJsonObject{{"uri", "gps://workspace/active-pipeline"}, {"name", "Active Pipeline"}, {"mimeType", "application/json"}},
            QJsonObject{{"uri", "gps://workspace/custom-plugins"}, {"name", "Custom Plugins"}, {"mimeType", "application/json"}},
        }},
    };
}

QJsonObject McpServerCore::handleResourcesRead(McpDocument* controller, const QJsonObject& params, bool* ok, QString* err) {
    const QString uri = params.value("uri").toString();
    QString mime = "text/markdown";
    QString text;

    if (uri == "gps://guide/driver-manual") {
        text = QString::fromUtf8(kDriverManualText);
    } else if (uri == "gps://guide/element-sdk") {
        text = QString::fromUtf8(kElementSdkGuideText);
    } else if (uri == "gps://guide/runtime-sdk") {
        text = QString::fromUtf8(kRuntimeSdkGuideText);
    } else if (uri == "gps://workspace/active-pipeline") {
        mime = "application/json";
        const QJsonObject state = {
            {"graph", serializeGraph(controller->plan())},
            {"validation", serializeUpdateResult(controller->result())},
        };
        text = QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Indented));
    } else if (uri == "gps://workspace/custom-plugins") {
        mime = "application/json";
        if (const IMcpTool* tool = tools_.find("list_custom_plugins")) {
            McpToolContext ctx{services_.tools, controller, this};
            bool isError = false;
            text = tool->execute(ctx, {}, &isError).value("content").toArray().at(0).toObject().value("text").toString();
        }
    } else {
        if (ok) *ok = false;
        if (err) *err = QString("Unknown resource URI: %1").arg(uri);
        return {};
    }

    if (ok) *ok = true;
    return {{"contents", QJsonArray{QJsonObject{{"uri", uri}, {"mimeType", mime}, {"text", text}}}}};
}

QJsonObject McpServerCore::handlePromptsList() {
    return {
        {"prompts", QJsonArray{
            QJsonObject{{"name", "architect_pipeline"},
                        {"description", "Clarify-first GStreamer/DeepStream pipeline architecture workflow"},
                        {"arguments", QJsonArray{QJsonObject{{"name", "goal"}, {"required", false}}}}},
            QJsonObject{{"name", "create_custom_element"},
                        {"description", "Scaffold, implement, and build a C++17 element_sdk GstElement"},
                        {"arguments", QJsonArray{QJsonObject{{"name", "name"}, {"required", false}},
                                                 QJsonObject{{"name", "purpose"}, {"required", false}}}}},
            QJsonObject{{"name", "host_ui_integration_handoff"},
                        {"description", "Export compiled .so and generate Host UI Team Integration Prompt"},
                        {"arguments", QJsonArray{QJsonObject{{"name", "moduleName"}, {"required", false}},
                                                 QJsonObject{{"name", "targetAudience"}, {"required", false}}}}},
        }},
    };
}

QJsonObject McpServerCore::handlePromptsGet(const QJsonObject& params, bool* ok, QString* err) {
    const QString name = params.value("name").toString();
    const QJsonObject args = params.value("arguments").toObject();
    QString desc;
    QString text;

    if (name == "architect_pipeline") {
        desc = "Clarify-first pipeline architecture workflow";
        text = QString(
                   "Follow Clarify -> Plan -> Mutate -> Validate:\n"
                   "1. Goal: %1\n"
                   "2. Call get_pipeline_state and search_elements/inspect_element to verify available GStreamer elements.\n"
                   "3. Clarify ambiguous media formats, hardware acceleration, or network/UDP offload requirements.\n"
                   "4. Mutate atomically via edit_pipeline, then call validate_pipeline and probe_pipeline_metrics.")
                   .arg(args.value("goal").toString("Design a real-time streaming pipeline"));
    } else if (name == "create_custom_element") {
        desc = "Create custom element_sdk plugin";
        text = QString(
                   "Create custom GstElement '%1' (%2):\n"
                   "1. Read gps://guide/element-sdk.\n"
                   "2. Call scaffold_custom_plugin with a valid PluginSpec JSON.\n"
                   "3. Implement processing logic via update_custom_plugin_code and compile with build_custom_plugin.")
                   .arg(args.value("name").toString("customnode"),
                        args.value("purpose").toString("custom frame/buffer processing"));
    } else if (name == "host_ui_integration_handoff") {
        desc = "Host UI integration handoff";
        text = QString(
                   "Prepare host integration handoff for module '%1' (audience: %2):\n"
                   "1. Ensure all runtime-adjustable properties are exposed via edit_pipeline (expose_param).\n"
                   "2. Call validate_pipeline, then export_pipeline_so.\n"
                   "3. Call generate_host_integration_prompt and deliver the resulting INTEGRATION.md prompt.")
                   .arg(args.value("moduleName").toString("pipeline_engine"),
                        args.value("targetAudience").toString("Host UI Team"));
    } else {
        if (ok) *ok = false;
        if (err) *err = QString("Unknown prompt: %1").arg(name);
        return {};
    }

    if (ok) *ok = true;
    return {
        {"description", desc},
        {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", QJsonObject{{"type", "text"}, {"text", text}}}}}},
    };
}

QJsonObject McpServerCore::handleToolsList() {
    QJsonArray tools;
    for (const auto& tool : tools_.items()) {
        tools.append(QJsonObject{
            {"name", tool->name()},
            {"description", tool->description()},
            {"inputSchema", tool->inputSchema()},
        });
    }
    return {{"tools", tools}};
}

QJsonObject McpServerCore::handleToolsCall(McpDocument* controller, const QJsonObject& params, bool* ok, QString* err) {
    const QString name = params.value("name").toString();
    const QJsonObject args = params.value("arguments").toObject();
    const IMcpTool* tool = tools_.find(name.toStdString());
    if (!tool) {
        const QString msg = QString("Unknown tool: %1").arg(name);
        if (ok) *ok = false;
        if (err) *err = msg;
        return toolTextResult(msg, true);
    }

    bool isError = false;
    McpToolContext ctx{services_.tools, controller, this};
    const QJsonObject res = tool->execute(ctx, args, &isError);

    if (ok) *ok = !isError;
    if (err && isError) {
        const QJsonArray content = res.value("content").toArray();
        *err = content.isEmpty() ? QStringLiteral("Tool failed") : content.at(0).toObject().value("text").toString();
    }
    return res;
}
