// appservices.h – what every document of the process shares, owned by GstPipeStudio: the GStreamer check, the factory
// catalog (one gps-inspect for all tabs), the component providers (the template library, the plugins), the view
// preferences and the hot-exit backups. Every
// Controller and the window get it; a new tab costs no probe and no helper process. What is remembered between starts
// is Settings.
#pragma once

#include <QObject>
#include <memory>

#include "backupservice.h"
#include "diagnosticlog.h"
#include "documenttiming.h"
#include "environmentservice.h"
#include "factorycatalog.h"
#include "mcpaudit.h"
#include "pluginlibrary.h"
#include "templatelibrary.h"
#include "viewpreferences.h"

class AppServices : public QObject {
    Q_OBJECT
public:
    explicit AppServices(QObject* parent = nullptr) : AppServices(DocumentTiming::fromEnvironment(), parent) {}
    explicit AppServices(DocumentTiming timing, QObject* parent = nullptr);
    AppServices(DocumentTiming timing, std::unique_ptr<IPluginBuilder> builder, QObject* parent = nullptr);

    const DocumentTiming& timing() const { return timing_; }

    EnvironmentService& environment() { return environment_; }
    FactoryCatalog& catalog() { return catalog_; }
    TemplateLibrary& library() { return library_; }
    PluginLibrary& plugins() { return plugins_; }
    // Everything that can be placed besides a single element, one section each in the picker and the Explorer.
    QList<ComponentProvider*> providers() { return {&library_, &plugins_}; }
    ComponentProvider* provider(const QString& kind) { return providerOf(providers(), kind); }
    // The target a session key ("<kind>:<value>") names, a provider's too; null when the kind is unknown.
    std::unique_ptr<SaveTarget> targetFor(const QString& sessionKey);
    ViewPreferences& view() { return view_; }
    BackupService& backups() { return backups_; }
    DiagnosticLog& diagnosticLog() { return diagnosticLog_; }
    McpAuditLogger& mcpAudit() { return mcpAudit_; }

private:
    // The catalog as the plugins see it (pluginlibrary.h).
    class PluginRegistry final : public IPluginRegistry {
    public:
        explicit PluginRegistry(FactoryCatalog& catalog) : catalog_(catalog) {}
        bool loaded() const override { return catalog_.loaded(); }
        const gps::FactoryEntry* entry(const QString& factory) const override { return catalog_.entry(factory); }
        void forgetFactory(const QString& factory) override { catalog_.forgetFactory(factory); }
        void reloadList() override { catalog_.reloadList(); }
        void reloadFactory(const QString& factory, std::function<void(bool)> done) override {
            catalog_.reloadFactory(factory, std::move(done));
        }

    private:
        FactoryCatalog& catalog_;
    };

    // The catalog as the templates see it (templatelibrary.h).
    class TemplateCatalog final : public ITemplateCatalog {
    public:
        explicit TemplateCatalog(FactoryCatalog& catalog) : catalog_(catalog) {}
        bool loaded() const override { return catalog_.loaded(); }
        QStringList missing(const gps::Graph& graph) const override { return catalog_.missing(graph); }
        bool installed(const QString& factory) const override { return catalog_.entry(factory) != nullptr; }
        const gps::FactoryDefinition* definition(const QString& factory) const override { return catalog_.definition(factory); }
        void describe(const QStringList& factories) override { catalog_.fetchInfos(factories, &catalog_, [](bool) {}); }

    private:
        FactoryCatalog& catalog_;
    };

    DocumentTiming timing_;
    FactoryCatalog catalog_;
    PluginRegistry registry_{catalog_};
    TemplateCatalog templateCatalog_{catalog_};
    EnvironmentService environment_{catalog_};
    TemplateLibrary library_{templateCatalog_};
    std::unique_ptr<IPluginBuilder> pluginBuilder_;
    PluginLibrary plugins_;
    ViewPreferences view_;
    BackupService backups_;
    DiagnosticLog diagnosticLog_;
    McpAuditLogger mcpAudit_;
};
