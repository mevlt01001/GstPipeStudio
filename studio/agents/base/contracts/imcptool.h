// imcptool.h – Lakos Protocol Class for modular MCP tools (zero data members, zero QtWidgets/GStreamer).
#pragma once

#include <QJsonObject>
#include <QString>

class AppServices;
class Controller;
class QObject;

struct McpToolContext {
    AppServices& services;
    Controller* controller = nullptr;
    QObject* asyncContext = nullptr;
};

class IMcpTool {
public:
    virtual ~IMcpTool() = default;

    virtual QString name() const = 0;
    virtual QString description() const = 0;
    virtual QJsonObject inputSchema() const = 0;
    virtual QJsonObject execute(McpToolContext& ctx, const QJsonObject& args, bool* isError) const = 0;
};
