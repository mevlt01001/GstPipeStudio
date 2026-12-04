#include "pipelinecompiler.h"

#include "boundaryports.h"
#include "modulebuild.h"
#include "moduledocs.h"
#include "modulename.h"
#include "modulesource.h"
#include "conf.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QThread>

#include <map>
#include <set>
#include <utility>
#include <vector>

using namespace moduleexport;

PipelineExportResult PipelineCompiler::compile(const gps::Graph& graph, const PipelineExportOptions& opts,
                                                   const ExportToolchain& tools) {
    PipelineExportResult res;
    if (const QString err = ModuleName::validate(opts.moduleName); !err.isEmpty()) {
        res.error = err;
        return res;
    }
    if (opts.outputDir.trimmed().isEmpty()) {
        res.error = "Output directory cannot be empty.";
        return res;
    }
    if (graph.empty()) {
        res.error = "Cannot export an empty pipeline.";
        return res;
    }
    if (!QDir().mkpath(opts.outputDir)) {
        res.error = "Cannot create output directory: " + opts.outputDir;
        return res;
    }

    // Flatten template instances via Inline conf round-trip.
    const std::string inlineConf = graph.toConf();
    gps::Graph flatGraph;
    std::string confErr;
    if (!gps::conf::read(inlineConf, &flatGraph, &confErr)) {
        res.error = "Failed to flatten pipeline: " + QString::fromStdString(confErr);
        return res;
    }
    flatGraph.instances.clear();
    for (auto& el : flatGraph.elements) el.group.clear();

    const std::vector<BoundaryPort> ports = collectBoundaryPorts(graph, flatGraph);

    // Copy custom plugin .so files used by factories in flatGraph into <outputDir>/plugins/
    if (opts.pluginModule) {
        QSet<QString> copied;
        for (const std::string& factory : flatGraph.factories()) {
            const QString mod = opts.pluginModule(QString::fromStdString(factory));
            if (mod.isEmpty() || !QFileInfo::exists(mod)) continue;
            const QString fileName = QFileInfo(mod).fileName();
            if (copied.contains(fileName)) continue;
            copied.insert(fileName);
            const QString dst = QDir(opts.outputDir).filePath("plugins/" + fileName);
            if (!copyFileOverwrite(mod, dst, &res.error)) return res;
        }
    }

    // Copy runtime_sdk headers (and pipeline.cpp if available) so outputDir is self-contained.
    if (opts.copyRuntimeHeaders) {
        const QString sdkDir = findRuntimeSdkDir(tools.runtimeSdkOverride);
        if (sdkDir.isEmpty()) {
            res.error = "runtime_sdk headers (gps_runtime/abi.h, pipeline.hpp) were not found.";
            return res;
        }
        const QString incOut = QDir(opts.outputDir).filePath("include/gps_runtime");
        if (!copyFileOverwrite(QDir(sdkDir).filePath("include/gps_runtime/abi.h"), QDir(incOut).filePath("abi.h"), &res.error))
            return res;
        if (!copyFileOverwrite(QDir(sdkDir).filePath("include/gps_runtime/pipeline.hpp"),
                               QDir(incOut).filePath("pipeline.hpp"), &res.error))
            return res;
        const QString pipelineCpp = QDir(sdkDir).filePath("src/pipeline.cpp");
        if (QFileInfo::exists(pipelineCpp)) {
            if (!copyFileOverwrite(pipelineCpp, QDir(opts.outputDir).filePath("src/pipeline.cpp"), &res.error)) return res;
        }
    }

    const QDir outDir(opts.outputDir);
    const QString moduleCppPath = outDir.filePath(opts.moduleName + "_module.cpp");
    const QString cmakePath = outDir.filePath("CMakeLists.txt");
    const QString integrationPath = outDir.filePath("INTEGRATION.md");
    const QString exampleHostPath = outDir.filePath("example_host.cpp");

    if (!writeTextFile(moduleCppPath, generateModuleSource(flatGraph, ports, opts.moduleName, opts.version, opts.description), &res.error)) return res;
    if (!writeTextFile(cmakePath, generateCMakeLists(opts.moduleName), &res.error)) return res;
    if (!writeTextFile(integrationPath, generateIntegrationDoc(flatGraph, ports, opts.moduleName, opts.version, opts.description), &res.error)) return res;
    if (!writeTextFile(exampleHostPath, generateExampleHost(opts.moduleName), &res.error)) return res;

    const QString& cmake = tools.cmake;
    if (cmake.isEmpty()) {
        res.error = "cmake executable was not found in PATH.";
        return res;
    }

    const QString buildDir = outDir.filePath("build");
    QStringList configureArgs = {"-S", outDir.absolutePath(), "-B", buildDir, "-DCMAKE_BUILD_TYPE=RelWithDebInfo"};
    if (!QFileInfo::exists(QDir(buildDir).filePath("CMakeCache.txt"))) {
        if (!tools.ninja.isEmpty()) configureArgs << "-G" << "Ninja";
    }
    if (!runProcess(cmake, configureArgs, outDir.absolutePath(), &res.output, &res.error)) return res;
    if (!runProcess(cmake, {"--build", buildDir, "--parallel"}, outDir.absolutePath(), &res.output, &res.error)) return res;

    const QString builtSo = QDir(buildDir).filePath("lib" + opts.moduleName + ".so");
    const QString finalSo = outDir.filePath("lib" + opts.moduleName + ".so");
    if (!QFileInfo::exists(builtSo)) {
        res.error = "Expected compiled library not found at " + builtSo;
        return res;
    }
    if (!copyFileOverwrite(builtSo, finalSo, &res.error)) return res;

    res.ok = true;
    res.soPath = finalSo;
    res.integrationDocPath = integrationPath;
    res.exampleHostPath = exampleHostPath;
    return res;
}

void PipelineCompiler::compileAsync(const gps::Graph& graph, const PipelineExportOptions& opts,
                                    const ExportToolchain& tools, QObject* context, OutputFn output, DoneFn done) {
    QPointer<QObject> guard(context);
    auto* thread = QThread::create([graph, opts, tools, guard, output = std::move(output), done = std::move(done)]() mutable {
        PipelineExportResult result = compile(graph, opts, tools);
        if (!guard) return;
        QMetaObject::invokeMethod(
            guard.data(),
            [result = std::move(result), output = std::move(output), done = std::move(done)]() mutable {
                if (output && !result.output.isEmpty()) {
                    for (const QString& line : result.output.split('\n', Qt::SkipEmptyParts)) output(line);
                }
                if (done) done(std::move(result));
            },
            Qt::QueuedConnection);
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

QString SharedLibPipelineExporter::exporterId() const { return QStringLiteral("shared_lib"); }

QString SharedLibPipelineExporter::validateName(const QString& name) const {
    return ModuleName::validate(name);
}

PipelineExportResult SharedLibPipelineExporter::exportGraph(const gps::Graph& graph,
                                                          const PipelineExportOptions& opts) const {
    return PipelineCompiler::compile(graph, opts, tools_);
}

void SharedLibPipelineExporter::compileAsync(const gps::Graph& graph, const PipelineExportOptions& opts,
                                             QObject* context, PipelineCompiler::OutputFn output,
                                             PipelineCompiler::DoneFn done) const {
    PipelineCompiler::compileAsync(graph, opts, tools_, context, std::move(output), std::move(done));
}
