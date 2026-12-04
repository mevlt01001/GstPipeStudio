// templatestore.h – saved templates as canvas template copies read or update them, answered by the studio's template library.
#pragma once

#include <QString>
#include <functional>

#include "graph.h"
#include "saveresult.h"

class QObject;

class TemplateStore {
public:
    virtual ~TemplateStore() = default;

    virtual const gps::Graph* plan(const QString& name) const = 0;  // nullptr when there is no such template
    virtual QString directory() const { return {}; }                // library folder on disk, if any
    virtual int revision(const QString& name) const = 0;            // the library's revision of it, 0 when there is none
    bool isNewer(const QString& name, int held) const { return revision(name) > held; }  // than a copy held at held
    virtual int nextRevision(const QString& name, int base) const = 0;  // the revision after both the library's and base
    // The name a new template may take, cleaned (except: a template's own name, when it is renamed). False with the
    // reason in error.
    virtual bool acceptName(const QString& wanted, QString* clean, QString* error, const QString& except = QString()) const = 0;
    virtual SaveResult save(const QString& name, gps::Graph content) = 0;  // a new template or its next revision

    // Lifetime-bound observers: callback fires while context is alive.
    virtual void onChanged(QObject* context, std::function<void()> callback) = 0;
    virtual void onRenamed(QObject* context, std::function<void(const QString& from, const QString& to)> callback) = 0;
};
