// documentcontext.h – what a document needs of the process it runs in, shared with the other documents: what GStreamer
// offers (the element catalog), the template library and the other component providers, where its backups go, its
// timings, how the user wants the canvas laid out, and what the GStreamer check found. The owner of the documents (the
// studio) gives it; a document knows nothing else of it.
#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include "backupstore.h"
#include "componentcatalog.h"
#include "componentprovider.h"
#include "documenttiming.h"
#include "elementcatalog.h"
#include "helperclient.h"
#include "icomponentdocuments.h"
#include "icomponentlibrary.h"
#include "layoutgraph.h"
#include "supportreport.h"
#include "templatestore.h"

class DocumentContext : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    virtual const DocumentTiming& timing() const = 0;
    virtual const HelperPaths& helpers() const = 0;
    virtual ElementCatalog& catalog() = 0;
    virtual TemplateStore& library() = 0;
    // Everything that can be placed besides a single element.
    virtual QList<ComponentProvider*> providers() = 0;
    ComponentProvider* provider(const QString& kind) { return providerOf(providers(), kind); }
    virtual QList<ComponentCatalog*> componentCatalogs() = 0;
    ComponentCatalog* componentCatalog(const QString& kind) { return providerOf(componentCatalogs(), kind); }
    virtual QList<IComponentLibrary*> componentLibraries() = 0;
    IComponentLibrary* componentLibrary(const QString& kind) { return providerOf(componentLibraries(), kind); }
    virtual IComponentDocuments* componentDocuments(const QString& kind) = 0;
    virtual BackupStore& backups() = 0;

    // ---- how the user wants the canvas laid out (View)
    virtual bool autoAlign() const = 0;      // every edit is followed by a nice alignment of the whole canvas
    virtual bool connectedMove() const = 0;  // dragging an element moves its connected component
    virtual layout::Routing linkStyle() const = 0;

    // ---- the GStreamer check
    virtual void describeEnvironment(SupportInfo& info) const = 0;  // the machine and GStreamer, for a support report
    virtual void checkEnvironment() = 0;                            // once more (the setup page's Retry)

signals:
    void environmentChecked(const QString& status);  // what the check found, in one line for a document's log
};
