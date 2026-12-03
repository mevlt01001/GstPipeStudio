// elementcatalog.h – what is known of the GStreamer factories, as a document and what shows it ask: the factory list,
// each factory's information, pad templates and traits, the questions that fetch what is not known yet, and the factories
// that can follow some caps. The studio's catalog answers it; a document knows only this.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

#include "catalog.h"
#include "contract.h"
#include "graph.h"

class ElementCatalog : public QObject {
    Q_OBJECT
public:
    using InfoCallback = std::function<void(const ElementInfo*)>;
    using NamesCallback = std::function<void(const QStringList&)>;

    using QObject::QObject;

    virtual void load() = 0;  // the factory list; ready() when it arrived
    virtual bool loaded() const = 0;

    virtual const std::vector<FactoryEntry>& entries() const = 0;
    virtual const ElementInfo* info(const QString& factory) const = 0;  // nullptr until fetchInfo() brought it
    virtual const gps::FactoryDefinition* definition(const QString& factory) const = 0;  // its pad templates, for the Pipeline
    virtual void forEachInfo(const std::function<void(const QString&, const ElementInfo&)>& visit) const = 0;  // every one fetched so far
    // The factory's row: from its fetched information, else from the list; nullptr when neither knows it.
    virtual const FactoryEntry* entry(const QString& factory) const = 0;
    virtual gps::TraitsFn traits() const = 0;

    // The questions to GStreamer. Each answer goes to done only while context (the asking object) still exists.
    virtual void fetchInfo(const QString& factory, QObject* context, InfoCallback done) = 0;  // done at once when cached; nullptr on failure
    virtual void fetchInfos(const QStringList& factories, QObject* context, std::function<void(bool)> done) = 0;
    virtual QStringList missing(const gps::Graph& graph) const = 0;  // the factories it uses that have no information yet
    void fetchMissing(const gps::Graph& graph, QObject* context, std::function<void(bool)> done) {
        fetchInfos(missing(graph), context, std::move(done));
    }
    virtual void fetchCompatible(const QString& caps, QObject* context, NamesCallback done) = 0;  // ranked factories that can follow these caps

signals:
    void ready();
    void factoryReloaded(const QString& factory);
    void infoArrived(const QString& factory);  // before the callbacks that waited for it run
    void notice(const QString& text);
    void logLine(const QString& line);
};
