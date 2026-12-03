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
#include "documentsession.h"
#include "documenttiming.h"
#include "environmentservice.h"
#include "factorycatalog.h"
#include "mcpservercore.h"
#include "pipelinecompiler.h"
#include "pluginlibrary.h"
#include "templatelibrary.h"
#include "viewpreferences.h"

// The context every document of the process runs in (DocumentContext, the documents' face).
class AppServices : public DocumentContext {
    Q_OBJECT
public:
    explicit AppServices(QObject* parent = nullptr) : AppServices(timingFromEnvironment(), parent) {}
    // GPS_VALIDATION_DEBOUNCE_MS, GPS_UPDATE_TIMEOUT_MS and GPS_BACKUP_DELAY_MS, each where it is a valid positive value.
    static DocumentTiming timingFromEnvironment();
    explicit AppServices(DocumentTiming timing, QObject* parent = nullptr);
    AppServices(DocumentTiming timing, std::unique_ptr<IPluginBuilder> builder, QObject* parent = nullptr);

    const DocumentTiming& timing() const override { return timing_; }

    EnvironmentService& environment() { return environment_; }
    FactoryCatalog& catalog() override { return catalog_; }
    TemplateLibrary& library() override { return library_; }
    PluginLibrary& plugins() { return plugins_; }
    // Everything that can be placed besides a single element, one section each in the picker and the Explorer.
    QList<ComponentProvider*> providers() override { return {&library_, &plugins_}; }
    // The target a session key ("<kind>:<value>") names, a provider's too; null when the kind is unknown.
    std::unique_ptr<SaveTarget> targetFor(const QString& sessionKey);
    ViewPreferences& view() { return view_; }
    BackupService& backups() override { return backups_; }
    DiagnosticLog& diagnosticLog() { return diagnosticLog_; }
    McpAuditLogger& mcpAudit() { return mcpAudit_; }
    // What an AI agent's server needs of the process: the catalog, the plugins, the exporter, a new document and the log.
    AgentServices agents();

    // ---- what a document asks of the view preferences and the GStreamer check
    bool autoAlign() const override { return view_.autoAlign(); }
    bool connectedMove() const override { return view_.connectedMove(); }
    layout::Routing linkStyle() const override { return view_.routing(); }
    void describeEnvironment(SupportInfo& info) const override;
    void checkEnvironment() override { environment_.check(); }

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
    EnvironmentService environment_;
    TemplateLibrary library_{templateCatalog_};
    std::unique_ptr<IPluginBuilder> pluginBuilder_;
    PluginLibrary plugins_;
    ViewPreferences view_;
    SharedLibPipelineExporter exporter_;
    BackupService backups_;
    DiagnosticLog diagnosticLog_;
    McpAuditLogger mcpAudit_;
};
