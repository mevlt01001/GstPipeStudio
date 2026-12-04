// componentprovider.h – what can be placed on a canvas besides a single GStreamer element: the template library now,
// a library of custom element plugins later. The picker, the Explorer and the Controller reach every provider through
// this one interface, so a new kind of component needs a provider and nothing else.
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <memory>

#include "componentcatalog.h"
#include "icomponentdocuments.h"
#include "icomponentlibrary.h"

class SaveTarget;

class ComponentProvider : public ComponentCatalog {
    Q_OBJECT
public:
    using ComponentCatalog::ComponentCatalog;

    // A restored document may have a backup even after its library entry disappears.
    using DocumentAccess = IComponentDocuments::DocumentAccess;
    virtual std::unique_ptr<SaveTarget> documentTarget(const QString& id, DocumentAccess access, QString* error = nullptr);

    // Managing the components. A provider offers in actions() what it supports; the rest refuse.
    virtual QList<ComponentAction> actions(const QString& id) const;
    virtual bool canCreate() const { return false; }
    virtual bool canImport() const { return false; }
    virtual QString nameError(const QString& id, const QString& wanted) const;  // why it cannot be renamed so, "" when it can
    virtual bool rename(const QString& id, const QString& to, QString* newId, QString* error);  // says renamed()
    virtual bool remove(const QString& id);  // to the trash
    virtual QString removalNote(const QString& id) const;  // what deleting it means for the projects that use it
    virtual bool exportTo(const QString& id, const QString& file, QString* error) const;
    virtual QString importFrom(const QString& file, QString* error);  // the id it got, "" when refused
    virtual void reload() {}  // reads its components again (Refresh)

signals:
    void renamed(const QString& from, const QString& to);  // the open tab of from, and every copy of it, follow
};
