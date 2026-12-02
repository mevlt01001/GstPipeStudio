// pipeline_tools.h – MCP tools for reading, editing, validating, and probing pipelines.
#pragma once

#include "imcptool.h"

class GetPipelineStateTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class EditPipelineTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class ValidatePipelineTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};

class ProbePipelineMetricsTool final : public IMcpTool {
public:
    QString name() const override;
    QString description() const override;
    QJsonObject inputSchema() const override;
    QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const override;
};
