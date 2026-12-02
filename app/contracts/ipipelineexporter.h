// ipipelineexporter.h – Lakos Protocol Class for pipeline export backends (zero data members, zero QtWidgets/GStreamer).
#pragma once

#include <QString>

#include "graph.h"

class PluginLibrary;

struct PipelineExportOptions {
    QString moduleName;
    QString outputDir;
    QString version = "0.1.0";
    QString description;
    bool copyRuntimeHeaders = true;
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
    virtual PipelineExportResult exportGraph(const gps::Graph& graph, const PipelineExportOptions& opts,
                                             const PluginLibrary* plugins = nullptr) const = 0;
};
