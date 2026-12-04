// plugintoolchain.h – building a custom plugin and loading it: the compiler run, its diagnostics and the result.
#pragma once

#include <QList>
#include <QString>
#include <functional>
#include <vector>

#include "catalog.h"
#include "helperclient.h"
#include "pluginstore.h"

class QObject;


class DiagnosticParser {
public:
    static QList<BuildDiagnostic> parse(const QString& output);
};


struct PluginBuildRequest {
    QString id, directory;
};

class IPluginBuilder {
public:
    using Output = std::function<void(const QString&)>;
    using Done = std::function<void(PluginBuildResult)>;
    virtual ~IPluginBuilder() = default;
    virtual void build(const PluginBuildRequest& request, QObject* context, Output output, Done done) = 0;
};

class CMakePluginBuilder final : public IPluginBuilder {
public:
    struct Options {
        QString cmake, pkgConfig, cxx, ninja;
        QString sdkOverride, sdkBuildDirectory;
        HelperPaths helpers;
    };

    explicit CMakePluginBuilder(Options options);
    void build(const PluginBuildRequest& request, QObject* context, Output output, Done done) override;
    void setHelpers(const HelperPaths& helpers) { options_.helpers = helpers; }

private:
    QString sdkDirectory() const;
    Options options_;
};

namespace PluginModules {

using ProbeDone = std::function<void(std::vector<gps::FactoryEntry>, const QString&)>;
void inspect(const QString& module, const HelperPaths& helpers, QObject* context, ProbeDone done);
bool publish(const QString& source, const QString& destination, QString* error);

}  // namespace PluginModules
