// export_tools.h – MCP tools for exporting compiled pipeline .so modules and host integration prompts.
#pragma once

#include "imcptool.h"

class ExportPipelineSoTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class GenerateHostIntegrationPromptTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};
