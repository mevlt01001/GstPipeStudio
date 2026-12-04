// templatestore.h – a library of templates as the copies on a canvas ask it: a template's plan and revision, the name a
// new one may take, and writing one. It is a component provider, so its changed() and renamed() say when it moved on.
// The studio's template library answers it; a document's template copies know only this.
#pragma once

#include <QString>

#include "componentprovider.h"
#include "graph.h"
#include "saveresult.h"

class TemplateStore : public ComponentProvider {
public:
    explicit TemplateStore(QObject* parent = nullptr) : ComponentProvider(parent) {}

    virtual const gps::Graph* plan(const QString& name) const = 0;  // nullptr when there is no such template
    virtual QString directory() const { return {}; }                // library folder on disk, if any
    virtual int revision(const QString& name) const = 0;            // the library's revision of it, 0 when there is none
    bool isNewer(const QString& name, int held) const { return revision(name) > held; }  // than a copy held at held
    virtual int nextRevision(const QString& name, int base) const = 0;  // the revision after both the library's and base
    // The name a new template may take, cleaned (except: a template's own name, when it is renamed). False with the
    // reason in error.
    virtual bool acceptName(const QString& wanted, QString* clean, QString* error, const QString& except = QString()) const = 0;
    virtual SaveResult save(const QString& name, gps::Graph content) = 0;  // a new template or its next revision
};
