// templatelibrary.h – the user's saved multi-element presets ("templates"): one .conf per template in the template directory.
// One library serves every tab of the process and is the only reader and writer of that folder: it checks names,
// counts revisions, renames, deletes, imports and exports. Every write says changed(), and every tab reads it again.
// It is the component provider of templates: the picker and the Explorer list it like any other provider.
#pragma once

#include <QList>
#include <QString>
#include <functional>
#include <vector>

#include "componentcatalog.h"
#include "icomponentdocuments.h"
#include "icomponentlibrary.h"
#include "templatestore.h"
#include "graph.h"
#include "saveresult.h"
#include "savetarget.h"

// What the templates need of the element catalog to describe a template: whether it has its list, the factories a
// template uses that it has not described yet, whether a factory is installed, the definition of one it described, and
// to describe more. The owner hands in the catalog it keeps (AppServices) and calls reload() when the catalog is ready.
class ITemplateCatalog {
public:
    virtual ~ITemplateCatalog() = default;
    virtual bool loaded() const = 0;
    virtual QStringList missing(const gps::Graph& graph) const = 0;
    virtual bool installed(const QString& factory) const = 0;
    virtual const gps::FactoryDefinition* definition(const QString& factory) const = 0;
    virtual void describe(const QStringList& factories) = 0;
};

class TemplateLibrary : public ComponentCatalog, public IComponentDocuments, public IComponentLibrary, public TemplateStore {
    Q_OBJECT
public:
    // Reads the folder now; its components are described with what the catalog knows of their factories.
    TemplateLibrary(ITemplateCatalog& catalog, QString directory, QString projectsRegistryFile,
                    QObject* parent = nullptr);
    void setPaths(const QString& directory, const QString& projectsRegistryFile);
    QString directory() const override { return directory_; }

    static ComponentRef ref(const QString& name) { return {kKind, name}; }
    QString file(const QString& name) const;

    // ---- as a component provider
    using DocumentAccess = IComponentDocuments::DocumentAccess;
    static constexpr const char* kKind = "template";
    QString kind() const override { return kKind; }
    QString title() const override { return "Templates"; }
    QString emptyHint() const override { return "Select elements and use Save as template"; }
    QList<ComponentInfo> components() const override;
    gps::Graph peek(const QString& name) const override { return content(name); }
    std::optional<gps::NodeRef> place(gps::Graph& g, const QString& name, double x, double y) const override;
    std::unique_ptr<SaveTarget> documentTarget(const QString& id, DocumentAccess access, QString* error = nullptr) override;
    QList<ComponentAction> actions(const QString& name) const override;
    bool canImport() const override { return true; }

    QStringList names() const;  // in the folder's order
    const gps::Graph* plan(const QString& name) const override;  // nullptr when there is no such template
    gps::Graph content(const QString& name) const;      // a copy of it, empty when there is none
    int revision(const QString& name) const override;       // the library's revision of it, 0 when there is none
    int nextRevision(const QString& name, int base) const override;  // the revision after both the library's and base
    QStringList projectsUsing(const QString& name) const;   // .gpsproj files of the projects it is used in

    // The name a template may take: trimmed, '#' made '_', not empty, and neither the name nor its file taken by another
    // template (except is the template's own name, when it is renamed). False with the reason in error.
    bool acceptName(const QString& wanted, QString* clean, QString* error, const QString& except = QString()) const override;

    // The writes. Each says changed() when it wrote something.
    SaveResult save(const QString& name, gps::Graph content) override;  // a new template or its next revision
    void onChanged(QObject* context, std::function<void()> callback) override;
    void onRenamed(QObject* context, std::function<void(const QString& from, const QString& to)> callback) override;
    QString nameError(const QString& name, const QString& wanted) const override;  // acceptName, as a component
    bool rename(const QString& from, const QString& to, QString* clean, QString* error) override;
    bool remove(const QString& name) override;  // to the trash; projects that use it keep their own copy in templates/
    QString removalNote(const QString& name) const override;
    bool exportTo(const QString& name, const QString& file, QString* error) const override;
    QString importFrom(const QString& file, QString* error) override;  // the name it got, "" when refused
    void reload() override;  // reads the folder again

signals:
    void renamed(const QString& from, const QString& to);

private:
    QString holder(const QString& name, const QString& except) const;  // the other template with this name or file, "" if none
    SaveResult write(const QString& name, gps::Graph content, const QString& replacing);  // the file and its history, no signal
    void describe();  // asks the catalog for the factories its templates use that it has not described yet

    ITemplateCatalog& catalog_;
    QString directory_;
    QString projectsRegistryFile_;
    std::vector<gps::Graph> plans_;
};

// A template of the library, edited as a canvas: Save writes its next revision.
class LibraryTemplateTarget final : public SaveTarget {
public:
    LibraryTemplateTarget(const QString& name, TemplateLibrary& library) : name_(name), library_(library) {}

    QString title() const override { return "Template: " + name_; }
    QString path() const override;
    QString sessionKey() const override;
    QString libraryTemplate() const override { return name_; }
    QString runBlockedReason() const override { return "A template runs inside a pipeline: add it to one with Add template"; }
    QString saveAsBlockedReason() const override { return "A template is saved to the library: use Save as template"; }
    SaveResult write(const gps::Graph& plan) override;

private:
    QString name_;
    TemplateLibrary& library_;
};
