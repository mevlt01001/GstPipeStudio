// export_tools.cpp – see export_tools.h.
#include "export_tools.h"

#include <QStringList>

#include "appservices.h"
#include "controller.h"
#include "mcp_tool_helpers.h"
#include "pipelinecompiler.h"

QString ExportPipelineSoTool::name() const { return QStringLiteral("export_pipeline_so"); }

QString ExportPipelineSoTool::description() const {
    return QStringLiteral("Compile the active pipeline into a dual-personality .so module.");
}

QJsonObject ExportPipelineSoTool::inputSchema() const {
    return makeSchema({{"moduleName", QJsonObject{{"type", "string"}}},
                       {"outputDir", QJsonObject{{"type", "string"}}},
                       {"version", QJsonObject{{"type", "string"}}},
                       {"description", QJsonObject{{"type", "string"}}}},
                      {"moduleName", "outputDir"});
}

QJsonObject ExportPipelineSoTool::execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    PipelineExportOptions opts;
    opts.moduleName = args.value("moduleName").toString();
    opts.outputDir = args.value("outputDir").toString();
    if (args.contains("version")) opts.version = args.value("version").toString();
    if (args.contains("description")) opts.description = args.value("description").toString();

    const PluginLibrary& plugins = ctx.services.plugins();
    opts.pluginModule = [&plugins](const QString& factory) { return plugins.publishedModule(factory); };

    const SharedLibPipelineExporter exporter;
    const PipelineExportResult res = exporter.exportGraph(ctx.controller->plan(), opts);
    if (isError) *isError = !res.ok;
    return toolJsonResult({{"ok", res.ok},
                           {"soPath", res.soPath},
                           {"integrationDocPath", res.integrationDocPath},
                           {"exampleHostPath", res.exampleHostPath},
                           {"output", res.output},
                           {"error", res.error}},
                          !res.ok);
}

QString GenerateHostIntegrationPromptTool::name() const { return QStringLiteral("generate_host_integration_prompt"); }

QString GenerateHostIntegrationPromptTool::description() const {
    return QStringLiteral("Generate a Host UI Team Integration Prompt for embedding the exported pipeline .so.");
}

QJsonObject GenerateHostIntegrationPromptTool::inputSchema() const {
    return makeSchema({{"moduleName", QJsonObject{{"type", "string"}}},
                       {"targetAudience", QJsonObject{{"type", "string"}}},
                       {"extraNotes", QJsonObject{{"type", "string"}}}},
                      {"moduleName"});
}

QJsonObject GenerateHostIntegrationPromptTool::execute(McpToolContext& ctx, const QJsonObject& args,
                                                       bool* isError) const {
    if (!ctx.controller) {
        if (isError) *isError = true;
        return toolTextResult("No active controller", true);
    }
    const QString moduleName = args.value("moduleName").toString("pipeline_engine");
    const QString audience = args.value("targetAudience").toString("Host UI Team");
    const QString extra = args.value("extraNotes").toString();

    QStringList paramLines;
    for (const auto& ex : ctx.controller->plan().exposed) {
        paramLines.append(QString("- `%1` -> `%2.%3`").arg(fromStd(ex.name), fromStd(ex.element), fromStd(ex.property)));
    }
    if (paramLines.isEmpty()) paramLines.append("- (No exposed parameters yet — use `edit_pipeline` with `expose_param`)");

    QString prompt = QString(
                         "# Host UI Integration Handoff: `%1`\n\n"
                         "**Target Audience:** %2\n\n"
                         "## 1. Runtime Loading (`runtime_sdk/`)\n"
                         "Load the compiled `.so` using `gps::runtime::Pipeline` (`gps_pipeline_get_module_v1`):\n"
                         "```cpp\n"
                         "gps::runtime::Pipeline pipe;\n"
                         "pipe.open(\"./lib%1.so\");\n"
                         "pipe.start();\n"
                         "```\n\n"
                         "## 2. Exposed Runtime Parameters (`setParam` / `getParam`)\n"
                         "%3\n\n"
                         "## 3. Telemetry & Lifecycle\n"
                         "- Call `pipe.metrics()` on a UI timer for lock-free per-element latency and drop-rate telemetry.\n"
                         "- Call `pipe.pause()`, `pipe.stop()` cleanly on window/session teardown.\n")
                         .arg(moduleName, audience, paramLines.join('\n'));
    if (!extra.isEmpty()) prompt += QString("\n## 4. Additional Notes\n%1\n").arg(extra);

    return toolTextResult(prompt);
}
