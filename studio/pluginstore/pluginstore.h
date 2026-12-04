// pluginstore.h – custom element plugins as agent tools manage them, answered by the studio's plugin library.
#pragma once

#include <QList>
#include <QString>
#include <functional>

#include "pluginspec.h"

class QObject;

struct PluginSummary {
    QString id;
    QString title;
    QString description;
};

// One compiler message of a build.
struct BuildDiagnostic {
    QString file, severity, message;
    int line = 0;
    int column = 0;
};

struct PluginBuildResult {
    bool ok = false;
    QString error, output, module;
    QList<BuildDiagnostic> diagnostics;
};

class PluginStore {
public:
    virtual ~PluginStore() = default;

    virtual QList<PluginSummary> listPlugins() const = 0;
    virtual QString directory(const QString& id) const = 0;
    virtual QString sourcePath(const QString& id) const = 0;
    virtual QString publishedModule(const QString& id) const = 0;  // the built module GStreamer loads, "" before a build
    virtual QString statusText(const QString& id) const = 0;
    virtual bool createPlugin(const PluginSpec& spec, QString* error) = 0;
    virtual bool saveSource(const QString& id, const QString& text, QString* error) = 0;
    // Asynchronous: done gets the result while context still exists.
    virtual void buildPlugin(const QString& id, QObject* context, std::function<void(PluginBuildResult)> done) = 0;
};
