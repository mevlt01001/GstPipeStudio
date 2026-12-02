// pipeline_tools.cpp – see pipeline_tools.h.
#include "pipeline_tools.h"
#include "conf.h"

#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>

#include "appservices.h"
#include "boxplacement.h"
#include "controller.h"
#include "factorycatalog.h"
#include "helperclient.h"
#include "mcp_tool_helpers.h"

QString GetPipelineStateTool::name() const { return QStringLiteral("get_pipeline_state"); }

QString GetPipelineStateTool::description() const {
    return QStringLiteral("Get the active pipeline graph, exposed params, and last validation diagnostics.");
}

QJsonObject GetPipelineStateTool::inputSchema() const { return makeSchema({}); }

QJsonObject GetPipelineStateTool::execute(McpToolContext& ctx, const QJsonObject& /*args*/, bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    return toolJsonResult({
        {"graph", serializeGraph(ctx.controller->plan())},
        {"validation", serializeUpdateResult(ctx.controller->result())},
        {"busy", ctx.controller->busy()},
        {"busyReason", ctx.controller->busyReason()},
    });
}

QString EditPipelineTool::name() const { return QStringLiteral("edit_pipeline"); }

QString EditPipelineTool::description() const {
    return QStringLiteral("Apply an atomic batch of graph mutations as a single undoable transaction.");
}

QJsonObject EditPipelineTool::inputSchema() const {
    return makeSchema({{"operations", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "object"}}}}}},
                      {"operations"});
}

QJsonObject EditPipelineTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    const QJsonArray ops = args.value("operations").toArray();
    if (ops.isEmpty()) {
        if (isError) *isError = true;
        return toolTextResult("edit_pipeline requires a non-empty 'operations' array", true);
    }

    QStringList factoriesToFetch;
    for (const auto& val : ops) {
        const QJsonObject op = val.toObject();
        if (op.value("op").toString() == "add_element") {
            const QString f = op.value("factory").toString();
            if (!f.isEmpty() && !factoriesToFetch.contains(f)) factoriesToFetch.append(f);
        }
    }
    if (!factoriesToFetch.isEmpty()) {
        bool missingAny = false;
        for (const QString& f : factoriesToFetch) {
            if (!ctx.services.catalog().info(f)) {
                missingAny = true;
                break;
            }
        }
        if (missingAny) {
            QEventLoop loop;
            QTimer timer;
            timer.setSingleShot(true);
            QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
            ctx.services.catalog().fetchInfos(factoriesToFetch, ctx.asyncContext, [&](bool) { loop.quit(); });
            timer.start(10000);
            loop.exec();
        }
    }

    QStringList created;
    bool wantAlign = false;
    QStringList launchDescriptions;
    QString err;

    const bool ok = ctx.controller->applyBatchEdit("MCP edit_pipeline", [&](gps::Graph& g, QString* localErr) {
        QHash<QString, QString> aliases;
        std::vector<std::string> unpositioned;
        auto resolve = [&](const QString& name) { return aliases.value(name, name); };

        for (int i = 0; i < ops.size(); ++i) {
            const QJsonObject opObj = ops.at(i).toObject();
            const QString op = opObj.value("op").toString();

            if (op == "clear") {
                g = gps::Graph{};
                aliases.clear();
                unpositioned.clear();
            } else if (op == "add_element") {
                const QString factory = opObj.value("factory").toString();
                if (factory.isEmpty()) {
                    *localErr = QString("op[%1] add_element missing 'factory'").arg(i);
                    return false;
                }
                gps::Props props;
                const QJsonObject pObj = opObj.value("props").toObject();
                for (auto it = pObj.begin(); it != pObj.end(); ++it) {
                    props[toStd(it.key())] = toStd(it.value().toVariant().toString());
                }
                const bool hasCoords = opObj.contains("x") || opObj.contains("y");
                const double x = opObj.value("x").toDouble(0.0);
                const double y = opObj.value("y").toDouble(0.0);
                const std::string added = g.addElement(toStd(factory), props, x, y);
                const QString addedQ = fromStd(added);
                created.append(addedQ);
                if (!hasCoords) unpositioned.push_back(added);
                const QString alias = opObj.value("id").toString(opObj.value("alias").toString());
                if (!alias.isEmpty()) aliases.insert(alias, addedQ);
            } else if (op == "remove_element") {
                const QString elem = resolve(opObj.value("element").toString());
                const bool autoHeal = opObj.value("autoHeal").toBool(true);
                if (!g.deleteElement(toStd(elem), autoHeal)) {
                    *localErr = QString("op[%1] remove_element failed for '%2'").arg(i).arg(elem);
                    return false;
                }
            } else if (op == "set_property") {
                const QString elem = resolve(opObj.value("element").toString());
                gps::Element* e = g.find(toStd(elem));
                if (!e) {
                    *localErr = QString("op[%1] set_property: element '%2' not found").arg(i).arg(elem);
                    return false;
                }
                gps::Props props = e->props;
                if (opObj.contains("properties") && opObj.value("properties").isObject()) {
                    const QJsonObject pObj = opObj.value("properties").toObject();
                    for (auto it = pObj.begin(); it != pObj.end(); ++it) {
                        if (it.value().isNull())
                            props.erase(toStd(it.key()));
                        else
                            props[toStd(it.key())] = toStd(it.value().toVariant().toString());
                    }
                } else {
                    const QString prop = opObj.value("property").toString();
                    if (prop.isEmpty()) {
                        *localErr = QString("op[%1] set_property missing 'property'").arg(i);
                        return false;
                    }
                    if (opObj.value("value").isNull())
                        props.erase(toStd(prop));
                    else
                        props[toStd(prop)] = toStd(opObj.value("value").toVariant().toString());
                }
                if (!g.setProps(e->name, props)) {
                    *localErr = QString("op[%1] set_property failed for '%2'").arg(i).arg(elem);
                    return false;
                }
            } else if (op == "expose_param") {
                const QString paramName = opObj.value("name").toString();
                const QString elem = resolve(opObj.value("element").toString());
                const QString prop = opObj.value("property").toString();
                if (paramName.isEmpty() || elem.isEmpty() || prop.isEmpty()) {
                    *localErr = QString("op[%1] expose_param requires name, element, property").arg(i);
                    return false;
                }
                auto exposed = g.exposed;
                auto it = std::find_if(exposed.begin(), exposed.end(),
                                       [&](const gps::ExposedParam& p) { return p.name == toStd(paramName); });
                if (it != exposed.end()) {
                    it->element = toStd(elem);
                    it->property = toStd(prop);
                } else {
                    exposed.push_back({toStd(paramName), toStd(elem), toStd(prop)});
                }
                g.setExposed(exposed);
            } else if (op == "connect") {
                const QString src = resolve(opObj.value("src").toString());
                const QString srcPad = opObj.value("srcPad").toString("src");
                const QString sink = resolve(opObj.value("sink").toString());
                const QString sinkPad = opObj.value("sinkPad").toString("sink");
                const QString caps = opObj.value("caps").toString();
                if (!g.linkExisting(toStd(src), toStd(srcPad), toStd(sink), toStd(sinkPad), toStd(caps))) {
                    *localErr = QString("op[%1] connect failed: %2.%3 -> %4.%5").arg(i).arg(src, srcPad, sink, sinkPad);
                    return false;
                }
            } else if (op == "disconnect") {
                const QString src = resolve(opObj.value("src").toString());
                const QString srcPad = opObj.value("srcPad").toString("src");
                if (!g.disconnectLink(toStd(src), toStd(srcPad))) {
                    *localErr = QString("op[%1] disconnect failed: %2.%3").arg(i).arg(src, srcPad);
                    return false;
                }
            } else if (op == "set_link_caps") {
                const QString src = resolve(opObj.value("src").toString());
                const QString srcPad = opObj.value("srcPad").toString("src");
                const QString caps = opObj.value("caps").toString();
                if (!g.setCaps(toStd(src), toStd(srcPad), toStd(caps))) {
                    *localErr = QString("op[%1] set_link_caps failed: %2.%3").arg(i).arg(src, srcPad);
                    return false;
                }
            } else if (op == "add_gst_launch") {
                const QString desc = opObj.value("description").toString();
                if (desc.isEmpty()) {
                    *localErr = QString("op[%1] add_gst_launch missing 'description'").arg(i);
                    return false;
                }
                launchDescriptions.append(desc);
            } else if (op == "auto_align") {
                wantAlign = true;
            } else {
                *localErr = QString("op[%1] unknown operation '%2'").arg(i).arg(op);
                return false;
            }
        }
        if (!wantAlign) {
            for (const std::string& name : unpositioned) {
                BoxPlacement::placeNew(g, {name}, [](const std::string&) { return 110.0; });
            }
        }
        return true;
    }, &err);

    if (!ok) {
        if (isError) *isError = true;
        return toolTextResult(err.isEmpty() ? QStringLiteral("edit_pipeline rejected") : err, true);
    }

    for (const QString& desc : launchDescriptions) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        ctx.controller->addLaunch(desc, Controller::kFree, Controller::kFree, [&](const QStringList& added) {
            created.append(added);
            loop.quit();
        });
        timer.start(15000);
        loop.exec();
    }

    if (wantAlign) ctx.controller->niceAlign();

    QJsonArray createdArr;
    for (const QString& c : created) createdArr.append(c);
    return toolJsonResult({{"ok", true}, {"created", createdArr}, {"graph", serializeGraph(ctx.controller->plan())}});
}

QString ValidatePipelineTool::name() const { return QStringLiteral("validate_pipeline"); }

QString ValidatePipelineTool::description() const {
    return QStringLiteral("Validate the active pipeline with gps-update and return diagnostics & negotiated pads.");
}

QJsonObject ValidatePipelineTool::inputSchema() const { return makeSchema({}); }

QJsonObject ValidatePipelineTool::execute(McpToolContext& ctx, const QJsonObject& /*args*/, bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    if (ctx.controller->plan().empty()) {
        return toolJsonResult({
            {"status", "empty"},
            {"message", "Pipeline is empty"},
            {"complete", false},
            {"diagnostics", QJsonArray{}},
            {"pads", QJsonArray{}},
        });
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    bool finished = false;
    auto conn = QObject::connect(ctx.controller, &Controller::updateFinished, &loop, [&](bool) {
        finished = true;
        loop.quit();
    });
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);

    if (!ctx.controller->refresh()) {
        if (!ctx.controller->updating()) {
            QObject::disconnect(conn);
            if (isError) *isError = true;
            return toolTextResult(
                ctx.controller->busyReason().isEmpty() ? "Unable to start validation" : ctx.controller->busyReason(),
                true);
        }
    }
    timer.start(30000);
    if (!finished) loop.exec();
    QObject::disconnect(conn);

    if (!finished) {
        if (isError) *isError = true;
        return toolTextResult("validate_pipeline timed out waiting for gps-update", true);
    }
    return toolJsonResult(serializeUpdateResult(ctx.controller->result()));
}

QString ProbePipelineMetricsTool::name() const { return QStringLiteral("probe_pipeline_metrics"); }

QString ProbePipelineMetricsTool::description() const {
    return QStringLiteral("Run a short gps-monitor probe on the active pipeline and return telemetry samples.");
}

QJsonObject ProbePipelineMetricsTool::inputSchema() const {
    return makeSchema({{"durationMs", QJsonObject{{"type", "integer"}}}});
}

QJsonObject ProbePipelineMetricsTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    if (ctx.controller->plan().empty()) {
        if (isError) *isError = true;
        return toolTextResult("Cannot probe empty pipeline", true);
    }

    const int durationMs = std::clamp(args.value("durationMs").toInt(1500), 200, 15000);
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        if (isError) *isError = true;
        return toolTextResult("Failed to create temporary directory for probe", true);
    }
    const QString confPath = tmp.filePath("probe.conf");
    std::string saveErr;
    if (!gps::conf::save(ctx.controller->plan(), toStd(confPath), &saveErr)) {
        if (isError) *isError = true;
        return toolTextResult(fromStd(saveErr), true);
    }

    QEventLoop loop;
    QJsonArray samples;
    QJsonArray latestElements;
    HelperResult finalResult;
    bool gotResult = false;

    HelperClient* client = HelperClient::run(
        ctx.asyncContext, "gps-monitor", {confPath}, durationMs + 5000, [](const QString&) {},
        [&](const HelperResult& res) {
            finalResult = res;
            gotResult = true;
            loop.quit();
        },
        [&](const QString& line) {
            gps::TelemetrySample sample;
            if (gps::fromJson(toStd(line), &sample)) {
                QJsonArray elems;
                for (const auto& e : sample.elements) {
                    elems.append(QJsonObject{
                        {"element", fromStd(e.element)},
                        {"ageMs", e.ageMs},
                        {"queueMs", e.queueMs},
                        {"processingMs", e.processingMs},
                        {"pendingMs", e.pendingMs},
                        {"processingCycles", static_cast<qint64>(e.processingCycles)},
                        {"dropRatePercent", e.dropRatePercent},
                        {"qosProcessed", static_cast<qint64>(e.qosProcessed)},
                        {"qosDropped", static_cast<qint64>(e.qosDropped)},
                        {"inputBuffers", static_cast<qint64>(e.inputBuffers)},
                        {"outputBuffers", static_cast<qint64>(e.outputBuffers)},
                    });
                }
                latestElements = elems;
                samples.append(QJsonObject{{"elapsedMs", sample.elapsedMs}, {"elements", elems}});
            }
        });

    QTimer::singleShot(durationMs, client, [client] { client->interrupt(2000); });
    if (!gotResult) loop.exec();

    gps::RunResult runRes;
    finalResult.read(&runRes);
    return toolJsonResult({
        {"status", fromStd(runRes.status)},
        {"message", fromStd(runRes.message)},
        {"ms", runRes.ms},
        {"elements", latestElements},
        {"samples", samples},
    });
}
