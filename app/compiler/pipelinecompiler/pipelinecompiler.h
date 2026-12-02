// pipelinecompiler.h – a pipeline exported as a standalone shared library (.so) on the runtime SDK: its name rules, generated sources and build.
#pragma once

#include <QString>
#include <functional>

#include "graph.h"
#include "ipipelineexporter.h"

class PluginLibrary;
class QObject;

class PipelineCompiler {
public:
    using OutputFn = std::function<void(const QString&)>;
    using DoneFn = std::function<void(PipelineExportResult)>;

    static QString validateModuleName(const QString& name);
    static QString sanitizeModuleName(const QString& name);

    static PipelineExportResult compile(const gps::Graph& graph, const PipelineExportOptions& opts,
                                        const PluginLibrary* plugins = nullptr);

    static void compileAsync(const gps::Graph& graph, const PipelineExportOptions& opts, QObject* context,
                             OutputFn output, DoneFn done, const PluginLibrary* plugins = nullptr);
};

class SharedLibPipelineExporter final : public IPipelineExporter {
public:
    QString exporterId() const override;
    QString validateName(const QString& name) const override;
    PipelineExportResult exportGraph(const gps::Graph& graph, const PipelineExportOptions& opts,
                                     const PluginLibrary* plugins = nullptr) const override;
};
