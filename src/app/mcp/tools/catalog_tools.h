// catalog_tools.h – MCP tools for element discovery and studio manual.
#pragma once

#include "imcptool.h"

class GetStudioManualTool final : public IMcpTool {
public:
    explicit GetStudioManualTool(QString manualText);

    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;

private:
    QString manualText_;
};

class SearchElementsTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class InspectElementTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};
