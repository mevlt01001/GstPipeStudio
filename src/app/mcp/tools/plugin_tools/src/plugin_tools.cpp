// plugin_tools.cpp – see plugin_tools.h.
#include "plugin_tools.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QTimer>
#include <utility>

#include "appservices.h"
#include "mcp_tool_helpers.h"
#include "pluginlibrary.h"
#include "pluginspec.h"

QString ListCustomPluginsTool::name() const { return QStringLiteral("list_custom_plugins"); }

QString ListCustomPluginsTool::description() const {
    return QStringLiteral("List custom element_sdk plugins in the workspace library.");
}

QJsonObject ListCustomPluginsTool::inputSchema() const { return makeSchema({}); }

QJsonObject ListCustomPluginsTool::execute(McpToolContext& ctx, const QJsonObject& /*args*/, bool* /*isError*/) const {
    QJsonArray plugins;
    for (const auto& info : ctx.services.plugins().components()) {
        const QString id = info.ref.id;
        plugins.append(QJsonObject{
            {"id", id},
            {"title", info.title},
            {"description", info.description},
            {"status", ctx.services.plugins().statusText(id)},
            {"sourcePath", ctx.services.plugins().sourcePath(id)},
            {"publishedModule", ctx.services.plugins().publishedModule(id)},
        });
    }
    return toolJsonResult({{"plugins", plugins}});
}

QString ScaffoldCustomPluginTool::name() const { return QStringLiteral("scaffold_custom_plugin"); }

QString ScaffoldCustomPluginTool::description() const {
    return QStringLiteral("Create a new custom element_sdk plugin from a PluginSpec JSON.");
}

QJsonObject ScaffoldCustomPluginTool::inputSchema() const {
    return makeSchema({{"spec", QJsonObject{{"type", "object"}}}}, {"spec"});
}

QJsonObject ScaffoldCustomPluginTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    const QJsonObject specObj = args.contains("spec") ? args.value("spec").toObject() : args;
    PluginSpec spec;
    QString err;
    if (!PluginSpec::fromJson(specObj, &spec, &err)) {
        if (isError) *isError = true;
        return toolTextResult(err.isEmpty() ? "Invalid PluginSpec JSON" : err, true);
    }
    if (!ctx.services.plugins().createPlugin(spec, &err)) {
        if (isError) *isError = true;
        return toolTextResult(err, true);
    }
    return toolJsonResult({
        {"ok", true},
        {"id", spec.id},
        {"directory", ctx.services.plugins().directory(spec.id)},
        {"sourcePath", ctx.services.plugins().sourcePath(spec.id)},
    });
}

QString UpdateCustomPluginCodeTool::name() const { return QStringLiteral("update_custom_plugin_code"); }

QString UpdateCustomPluginCodeTool::description() const {
    return QStringLiteral("Update the C++17 source code of a custom plugin.");
}

QJsonObject UpdateCustomPluginCodeTool::inputSchema() const {
    return makeSchema({{"id", QJsonObject{{"type", "string"}}}, {"source", QJsonObject{{"type", "string"}}}},
                      {"id", "source"});
}

QJsonObject UpdateCustomPluginCodeTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    const QString id = args.value("id").toString();
    const QString source = args.value("source").toString();
    QString err;
    if (!ctx.services.plugins().saveSource(id, source, &err)) {
        if (isError) *isError = true;
        return toolTextResult(err, true);
    }
    return toolJsonResult({{"ok", true}, {"id", id}, {"sourcePath", ctx.services.plugins().sourcePath(id)}});
}

QString BuildCustomPluginTool::name() const { return QStringLiteral("build_custom_plugin"); }

QString BuildCustomPluginTool::description() const {
    return QStringLiteral("Compile and install a custom element_sdk plugin.");
}

QJsonObject BuildCustomPluginTool::inputSchema() const {
    return makeSchema({{"id", QJsonObject{{"type", "string"}}}}, {"id"});
}

QJsonObject BuildCustomPluginTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    const QString id = args.value("id").toString();
    if (id.isEmpty()) {
        if (isError) *isError = true;
        return toolTextResult("Missing required argument: id", true);
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    PluginBuildResult buildRes;
    bool done = false;
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);

    ctx.services.plugins().buildPlugin(id, ctx.asyncContext, [&](PluginBuildResult r) {
        buildRes = std::move(r);
        done = true;
        loop.quit();
    });
    timer.start(60000);
    if (!done) loop.exec();

    if (!done) {
        if (isError) *isError = true;
        return toolTextResult(QString("Build timed out for plugin: %1").arg(id), true);
    }

    QJsonArray diags;
    for (const auto& d : buildRes.diagnostics) {
        diags.append(QJsonObject{{"file", d.file},
                                 {"line", d.line},
                                 {"column", d.column},
                                 {"severity", d.severity},
                                 {"message", d.message}});
    }
    if (isError) *isError = !buildRes.ok;
    return toolJsonResult({{"ok", buildRes.ok},
                           {"id", id},
                           {"module", buildRes.module},
                           {"error", buildRes.error},
                           {"output", buildRes.output},
                           {"diagnostics", diags}},
                          !buildRes.ok);
}
