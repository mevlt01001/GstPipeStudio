// pipelinecompiler.h – a pipeline exported as a standalone shared library (.so) on the runtime SDK: its name rules, generated sources and build.
#pragma once

#include <QString>
#include <functional>

#include "graph.h"
#include "ipipelineexporter.h"

class QObject;

struct ExportToolchain {
    QString cmake;
    QString ninja;
    QString runtimeSdkOverride;
};

class PipelineCompiler {
public:
    using OutputFn = std::function<void(const QString&)>;
    using DoneFn = std::function<void(PipelineExportResult)>;

    static PipelineExportResult compile(const gps::Graph& graph, const PipelineExportOptions& opts,
                                        const ExportToolchain& tools = {});

    static void compileAsync(const gps::Graph& graph, const PipelineExportOptions& opts, const ExportToolchain& tools,
                             QObject* context, OutputFn output, DoneFn done);
};

class SharedLibPipelineExporter final : public IPipelineExporter {
public:
    explicit SharedLibPipelineExporter(ExportToolchain tools = {}) : tools_(std::move(tools)) {}

    QString exporterId() const override;
    QString validateName(const QString& name) const override;
    PipelineExportResult exportGraph(const gps::Graph& graph, const PipelineExportOptions& opts) const override;
    void compileAsync(const gps::Graph& graph, const PipelineExportOptions& opts, QObject* context,
                      PipelineCompiler::OutputFn output, PipelineCompiler::DoneFn done) const;

private:
    ExportToolchain tools_;
};
