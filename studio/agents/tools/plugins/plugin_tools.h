// plugin_tools.h – MCP tools for listing, scaffolding, editing, and building custom element_sdk plugins.
#pragma once

#include "imcptool.h"

class ListCustomPluginsTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class ScaffoldCustomPluginTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class UpdateCustomPluginCodeTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class BuildCustomPluginTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};
