// pluginlibrary.h – the custom plugins as a component provider: create, build, edit, import and export them, and their build state.
#pragma once

#include <QMap>
#include <QSet>

#include "componentcatalog.h"
#include "icomponentlibrary.h"
#include "pluginstore.h"
#include "pluginspec.h"
#include "plugintoolchain.h"

// What the plugins need of the element catalog: whether it is loaded and knows a factory, and to be told to read the
// plugins again after a build, an import or a removal. The owner hands in the catalog it keeps (AppServices).
class IPluginRegistry {
public:
    virtual ~IPluginRegistry() = default;
    virtual bool loaded() const = 0;
    virtual const gps::FactoryEntry* entry(const QString& factory) const = 0;
    virtual void forgetFactory(const QString& factory) = 0;
    virtual void reloadList() = 0;
    virtual void reloadFactory(const QString& factory, std::function<void(bool)> done) = 0;
};

enum class PluginBuildState { Untested, Building, Built, Outdated, Failed };

class PluginLibrary : public ComponentCatalog, public IComponentLibrary, public PluginStore {
    Q_OBJECT
public:
    // Call changed() when the registry has loaded: the plugins' availability shows then.
    PluginLibrary(IPluginRegistry& registry, IPluginBuilder& builder, const HelperPaths& helpers, QString directory,
                  QObject* parent = nullptr);
    void setDirectory(const QString& directory);
    void setHelpers(const HelperPaths& helpers) { helpers_ = helpers; }

    QString kind() const override { return "plugin"; }
    QString title() const override { return "Plugins"; }
    QString emptyHint() const override { return "Custom elements will appear here"; }
    QList<ComponentInfo> components() const override;
    gps::Graph peek(const QString& id) const override;
    QString placementError(const QString& id) const override;
    std::optional<gps::NodeRef> place(gps::Graph& graph, const QString& id, double x, double y) const override;
    QList<ComponentAction> actions(const QString& id) const override;
    bool canCreate() const override { return true; }
    bool canImport() const override { return true; }
    QString nameError(const QString& id, const QString& wanted) const override;
    bool rename(const QString& id, const QString& name, QString* newId, QString* error) override;
    bool remove(const QString& id) override;
    QString removalNote(const QString& id) const override;
    bool exportTo(const QString& id, const QString& destination, QString* error) const override;
    QString importFrom(const QString& path, QString* error) override;
    void importModule(const QString& path, QObject* context, std::function<void(const QString&, const QString&)> done);
    void reload() override;
    void onRenamed(QObject* context, std::function<void(const QString& from, const QString& to)> callback) override;

    QList<PluginSummary> listPlugins() const override;
    std::optional<PluginSpec> spec(const QString& id) const;
    QString newIdError(const QString& id) const;
    QString directory(const QString& id) const override;
    QString sourcePath(const QString& id) const override;
    QString moduleFileName(const QString& id) const;
    QString publishedModule(const QString& id) const override;
    PluginBuildState state(const QString& id) const;
    QString statusText(const QString& id) const override;
    PluginBuildResult lastBuild(const QString& id) const;
    bool createPlugin(const PluginSpec& spec, QString* error) override;
    bool updateSpec(const QString& id, const PluginSpec& spec, QString* error);
    bool saveSource(const QString& id, const QString& text, QString* error) override;
    void buildPlugin(const QString& id, QObject* context, IPluginBuilder::Done done) override;

signals:
    void renamed(const QString& from, const QString& to);
    void buildOutputLine(const QString& id, const QString& line);
    void notice(const QString& message);

private:
    struct Entry {
        PluginSpec spec;
        QString module;
        bool binaryOnly = false;
        QByteArray fingerprint;
        PluginBuildResult last;
    };

    const Entry* find(const QString& id) const;
    QString modulePath(const Entry& entry) const;
    QStringList moduleMembers(const Entry& entry) const;
    QByteArray fingerprint(const QString& id) const;
    bool writeManifest(const QString& at, const Entry& entry, QString* error) const;
    void writeBuildRecord(const QString& id);
    bool installEntry(const Entry& entry, const QString& sourceDirectory, QString* error);
    void buildFinished(const QString& id, const QString& root, const QByteArray& revision, PluginBuildResult result,
                       const IPluginBuilder::Done& done);
    IPluginRegistry& registry_;
    IPluginBuilder& builder_;
    HelperPaths helpers_;
    QString root_;
    QString lastLoadedRoot_;
    QMap<QString, Entry> entries_;
    QSet<QString> building_;
};
