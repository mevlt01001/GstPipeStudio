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

constexpr const char* kDriverManualText = R"(# GstPipeStudio MCP Driver Manual

## 1. Architecture (7-Unit Modular DAG)
1. **Pipeline** (`gstpipestudio/Pipeline/`): Pure C++17 authored `Graph`, topology rules, `GraphEditor` undo/redo, `.conf` codec, `TemplateInstance` semantics, `ElementDiagnostic`.
2. **ElementSDK** (`element_sdk/`): Pure C++17 `GstElement` custom plugin SDK (`VideoFrame`, `AudioFrame`, `ByteStreamAdapter`, `CustomMeta<T>`, `NVMM`, `Mailbox`, `BufferPool`, `DmaBuf`).
3. **RuntimeSDK** (`runtime_sdk/`): Standalone ABI-stable C99/C++17 host loader (`gps::runtime::Pipeline`: `open`, `start`, `pause`, `stop`, `setParam`, `pushFrame`, `setFrameCallback`, `metrics`).
4. **GstEngine** (`gstpipestudio/GstEngine/`): Native GStreamer inspection, `Builder`, `Importer`, lock-free `TelemetrySampler`, `Session`, and `gpsconf` plugin bridge.
5. **Application** (`gstpipestudio/Application/`): `Controller`, `EditSession`, `ValidationSession`, `RunSession`, `FactoryCatalog`, `PluginLibrary`, `PipelineCompiler`, `McpAuditLogger`, `McpServerCore`, `McpBridgeServer`.
6. **MCP (`gps-mcp`)**: Audited JSON-RPC 2.0 server + `QLocalServer` live GUI bridge.
7. **GUI** (`gstpipestudio/GUI/`): Qt6 Widgets canvas, Explorer, Plugin Studio, Telemetry Panel, and MCP Inspector.

## 2. Explicit Scope & Non-Goals
- **Does:** Design, validate, and debug arbitrary M->N GStreamer/DeepStream pipelines; scaffold/compile C++17 `element_sdk` plugins; compile authored pipelines into dual-personality `.so` modules + host integration prompts.
- **Does NOT:** Build domain-specific end-user desktop/web UIs; train ML/GAN models (wraps inference engines and exposes runtime controls); execute silent unlogged AI mutations (all MCP traffic is audited).
- **Remote GPU Offload:** Model explicitly with network/streaming elements (`udpsink`/`udpsrc`, `rtph264pay`/`depay`, `rtspsink`, `srtserversink`, `tcpclientsink`, or custom `element_sdk` nodes) and expose host-controllable parameters.

## 3. Recommended Loop: Clarify -> Plan -> Mutate -> Validate -> Export
1. **Clarify & Inspect:** Use `get_pipeline_state`, `search_elements`, `inspect_element`, and `list_custom_plugins` before inventing element names or properties.
2. **Plan:** Identify required elements, caps, exposed parameters, and any custom `element_sdk` nodes (`scaffold_custom_plugin`, `update_custom_plugin_code`, `build_custom_plugin`).
3. **Mutate Atomically:** Use `edit_pipeline` with a batch `operations` list (executes in a single Undo transaction).
4. **Validate & Probe:** Call `validate_pipeline` to inspect negotiated caps, pad reports, and `ElementDiagnostic`s; optionally call `probe_pipeline_metrics` for live `TelemetrySample` latency/drop data.
5. **Export & Handoff:** Call `export_pipeline_so` and `generate_host_integration_prompt` (e.g., for live-streamer GAN / UDP control host UIs).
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
