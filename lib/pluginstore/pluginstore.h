// pluginstore.h – the custom element plugins as an AI agent's tools ask them: each one's state, files and published
// module, making one from a specification, saving its source and building it. It is a component provider, so the
// plugins are its components. The studio's plugin library answers it; the tools know only this.
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <functional>

#include "componentprovider.h"
#include "pluginspec.h"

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

class PluginStore : public ComponentProvider {
public:
    explicit PluginStore(QObject* parent = nullptr) : ComponentProvider(parent) {}

    virtual QString directory(const QString& id) const = 0;
    virtual QString sourcePath(const QString& id) const = 0;
    virtual QString publishedModule(const QString& id) const = 0;  // the built module GStreamer loads, "" before a build
    virtual QString statusText(const QString& id) const = 0;
    virtual bool createPlugin(const PluginSpec& spec, QString* error) = 0;
    virtual bool saveSource(const QString& id, const QString& text, QString* error) = 0;
    // Asynchronous: done gets the result while context still exists.
    virtual void buildPlugin(const QString& id, QObject* context, std::function<void(PluginBuildResult)> done) = 0;
};
