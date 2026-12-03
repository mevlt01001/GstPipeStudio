// ipipelineexporter.h – Lakos Protocol Class for pipeline export backends (zero data members, zero QtWidgets/GStreamer).
#pragma once

#include <QString>
#include <functional>

#include "graph.h"

struct PipelineExportOptions {
    QString moduleName;
    QString outputDir;
    QString version = "0.1.0";
    QString description;
    bool copyRuntimeHeaders = true;
    // The published .so of a custom element's factory, "" for any other factory: copied into plugins/ beside the
    // module. The caller knows the custom plugins; empty when there are none.
    std::function<QString(const QString& factory)> pluginModule;
};

struct PipelineExportResult {
    bool ok = false;
    QString error;
    QString output;
    QString soPath;
    QString integrationDocPath;
    QString exampleHostPath;
};

class IPipelineExporter {
public:
    virtual ~IPipelineExporter() = default;

    virtual QString exporterId() const = 0;
    virtual QString validateName(const QString& name) const = 0;
    virtual PipelineExportResult exportGraph(const gps::Graph& graph, const PipelineExportOptions& opts) const = 0;
};
