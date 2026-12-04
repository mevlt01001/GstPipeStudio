// imcptool.h – an AI agent's tool (MCP) and what it works with: the document a request is for, as a protocol, and the
// process's catalog, plugins and exporter, as protocols. The studio's parts answer them; a tool knows only these.
#pragma once

#include <QJsonObject>
#include <QMetaObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <limits>

#include "elementcatalog.h"
#include "graph.h"
#include "ipipelineexporter.h"
#include "pluginstore.h"
#include "runtime.h"

class QObject;
struct HelperPaths;

// The document an agent's request works on.
class McpDocument {
public:
    static constexpr double kFree = std::numeric_limits<double>::quiet_NaN();  // no position given: a free spot

    virtual ~McpDocument() = default;
    virtual const gps::Graph& plan() const = 0;
    virtual const gps::UpdateResult& result() const = 0;  // the last validation
    virtual bool busy() const = 0;
    virtual QString busyReason() const = 0;
    virtual bool updating() const = 0;
    virtual bool refresh() = 0;  // validate again
    virtual bool niceAlign(const QStringList& elements = {}) = 0;
    virtual bool applyBatchEdit(const QString& action, const std::function<bool(gps::Graph&, QString*)>& change,
                                QString* error = nullptr) = 0;
    virtual bool addLaunch(const QString& description, double x, double y, std::function<void(const QStringList&)> onAdded) = 0;
    // done after each validation that finishes while receiver exists; disconnect the answer to stop.
    virtual QMetaObject::Connection onValidated(QObject* receiver, std::function<void(bool ok)> done) = 0;
};

// What the tools of one process share.
struct McpServices {
    ElementCatalog& catalog;
    PluginStore& plugins;
    const IPipelineExporter& exporter;
    const HelperPaths& helpers;
};

struct McpToolContext {
    McpServices& services;
    McpDocument* document = nullptr;  // null when there is none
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
