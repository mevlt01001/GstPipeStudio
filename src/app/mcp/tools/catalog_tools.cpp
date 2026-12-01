// catalog_tools.cpp – see catalog_tools.h.
#include "catalog_tools.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QTimer>
#include <algorithm>
#include <utility>

#include "appservices.h"
#include "factorycatalog.h"
#include "mcp_tool_helpers.h"

GetStudioManualTool::GetStudioManualTool(QString manualText) : manualText_(std::move(manualText)) {}

QString GetStudioManualTool::name() const { return QStringLiteral("get_studio_manual"); }

QString GetStudioManualTool::description() const {
    return QStringLiteral("Return the GstPipeStudio MCP Driver Manual and architecture guide.");
}

QJsonObject GetStudioManualTool::inputSchema() const { return makeSchema({}); }

QJsonObject GetStudioManualTool::execute(McpToolContext& /*ctx*/, const QJsonObject& /*args*/, bool* /*isError*/) const {
    return toolTextResult(manualText_);
}

QString SearchElementsTool::name() const { return QStringLiteral("search_elements"); }

QString SearchElementsTool::description() const {
    return QStringLiteral("Search available GStreamer/DeepStream element factories.");
}

QJsonObject SearchElementsTool::inputSchema() const {
    return makeSchema({{"query", QJsonObject{{"type", "string"}}},
                       {"role", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"source", "filter", "sink"}}}},
                       {"caps", QJsonObject{{"type", "string"}}},
                       {"limit", QJsonObject{{"type", "integer"}}}});
}

QJsonObject SearchElementsTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* /*isError*/) const {
    FactoryCatalog& catalog = ctx.services.catalog();
    if (!catalog.loaded()) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&catalog, &FactoryCatalog::ready, &loop, &QEventLoop::quit);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        catalog.load();
        timer.start(10000);
        if (!catalog.loaded()) loop.exec();
    }

    const QString query = args.value("query").toString().trimmed();
    const QString role = args.value("role").toString().trimmed().toLower();
    const QString caps = args.value("caps").toString().trimmed();
    const int limit = std::clamp(args.value("limit").toInt(50), 1, 200);

    QJsonArray matches;
    int total = 0;
    for (const auto& e : catalog.entries()) {
        if (role == "source" && !e.isSource) continue;
        if (role == "sink" && !e.isSink) continue;
        if (role == "filter" && !e.isFilter()) continue;

        const QString factory = fromStd(e.factory);
        const QString longName = fromStd(e.longName);
        const QString klass = fromStd(e.klass);
        const QString plugin = fromStd(e.plugin);

        if (!query.isEmpty() && !factory.contains(query, Qt::CaseInsensitive) &&
            !longName.contains(query, Qt::CaseInsensitive) && !klass.contains(query, Qt::CaseInsensitive) &&
            !plugin.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        if (!caps.isEmpty()) {
            if (const ElementInfo* info = catalog.info(factory)) {
                bool capsMatch = false;
                for (const auto& pt : info->padTemplates) {
                    if (fromStd(pt.caps).contains(caps, Qt::CaseInsensitive)) {
                        capsMatch = true;
                        break;
                    }
                }
                if (!capsMatch) continue;
            }
        }
        ++total;
        if (matches.size() < limit) {
            matches.append(QJsonObject{
                {"factory", factory},
                {"longName", longName},
                {"klass", klass},
                {"plugin", plugin},
                {"isSource", e.isSource},
                {"isSink", e.isSink},
                {"nvidia", e.nvidia},
                {"rank", e.rank},
            });
        }
    }
    return toolJsonResult({{"elements", matches}, {"total", total}});
}

QString InspectElementTool::name() const { return QStringLiteral("inspect_element"); }

QString InspectElementTool::description() const {
    return QStringLiteral("Inspect a GStreamer element factory's pads, properties, and caps.");
}

QJsonObject InspectElementTool::inputSchema() const {
    return makeSchema({{"factory", QJsonObject{{"type", "string"}}}}, {"factory"});
}

QJsonObject InspectElementTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    const QString factory = args.value("factory").toString().trimmed();
    if (factory.isEmpty()) {
        if (isError) *isError = true;
        return toolTextResult("Missing required argument: factory", true);
    }

    const ElementInfo* cached = ctx.services.catalog().info(factory);
    if (!cached) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        ctx.services.catalog().fetchInfo(factory, ctx.asyncContext, [&](const ElementInfo* info) {
            cached = info;
            loop.quit();
        });
        timer.start(10000);
        if (!cached) loop.exec();
    }

    if (!cached) {
        if (isError) *isError = true;
        return toolTextResult(QString("Factory not found or inspection timed out: %1").arg(factory), true);
    }

    QJsonArray padTemplates;
    for (const auto& pt : cached->padTemplates) {
        padTemplates.append(QJsonObject{
            {"name", fromStd(pt.name)},
            {"direction", fromStd(pt.direction)},
            {"presence", fromStd(pt.presence)},
            {"caps", fromStd(pt.caps)},
        });
    }
    QJsonArray properties;
    for (const auto& prop : cached->properties) {
        QJsonArray enums;
        for (const auto& ev : prop.enumValues) {
            enums.append(QJsonObject{{"nick", fromStd(ev.nick)}, {"name", fromStd(ev.name)}, {"value", fromStd(ev.value)}});
        }
        properties.append(QJsonObject{
            {"name", fromStd(prop.name)},
            {"nick", fromStd(prop.nick)},
            {"blurb", fromStd(prop.blurb)},
            {"kind", fromStd(prop.kind)},
            {"typeName", fromStd(prop.typeName)},
            {"defaultValue", fromStd(prop.defaultValue)},
            {"min", fromStd(prop.min)},
            {"max", fromStd(prop.max)},
            {"writable", prop.writable},
            {"readable", prop.readable},
            {"enumValues", enums},
        });
    }

    return toolJsonResult({
        {"factory", fromStd(cached->entry.factory)},
        {"longName", fromStd(cached->entry.longName)},
        {"klass", fromStd(cached->entry.klass)},
        {"plugin", fromStd(cached->entry.plugin)},
        {"description", fromStd(cached->description)},
        {"author", fromStd(cached->author)},
        {"padTemplates", padTemplates},
        {"properties", properties},
    });
}
