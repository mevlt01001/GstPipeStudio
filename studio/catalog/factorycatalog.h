// factorycatalog.h – what this installation's GStreamer offers, asked from gps-inspect once and kept for the session:
// the factory list, each factory's full information on first use, and the factories that can follow some caps.
#pragma once

#include <QHash>
#include <QSet>
#include <QObject>
#include <QStringList>
#include <functional>
#include <cstdint>
#include <map>
#include <vector>

#include "contract.h"
#include "elementcatalog.h"
#include "catalog.h"
#include "graph.h"
#include "helperclient.h"

class FactoryCatalog : public ElementCatalog {
    Q_OBJECT
public:
    explicit FactoryCatalog(const HelperPaths& helpers, QObject* parent = nullptr)
        : ElementCatalog(parent), helpers_(helpers) {}
    void setHelpers(const HelperPaths& helpers) { helpers_ = helpers; }

    void load() override;  // the factory list; ready() when it arrived
    void reloadList(std::function<void(bool)> done = {});
    void forgetFactory(const QString& factory);
    void reloadFactory(const QString& factory, std::function<void(bool)> done = {});
    bool loaded() const override { return loaded_; }
    const std::vector<FactoryEntry>& entries() const override { return entries_; }

    const ElementInfo* info(const QString& factory) const override;  // nullptr until fetchInfo() brought it
    const gps::FactoryDefinition* definition(const QString& factory) const override;  // its pad templates, as the Pipeline reads them
    void forEachInfo(const std::function<void(const QString&, const ElementInfo&)>& visit) const override;  // every one fetched so far
    // The factory's row: from its fetched information, else from the list; nullptr when neither knows it.
    const FactoryEntry* entry(const QString& factory) const override;
    // The questions to gps-inspect. The catalog serves every tab, so each answer goes to done only while context (the
    // asking tab's object) still exists: a tab closed meanwhile is not called back.
    void fetchInfo(const QString& factory, QObject* context, InfoCallback done) override;  // done at once when cached; nullptr on failure
    void fetchInfos(const QStringList& factories, QObject* context, std::function<void(bool)> done) override;
    QStringList missing(const gps::Graph& graph) const override;  // the factories it uses that have no information yet
    void fetchCompatible(const QString& caps, QObject* context, NamesCallback done) override;  // ranked factories that can follow these caps
    gps::TraitsFn traits() const override;


private:
    HelperClient* ask(const QStringList& args, std::function<void(const HelperResult&)> done);

    void requestInfo(const QString& factory, bool reload, std::function<void(bool)> done);

    HelperPaths helpers_;
    std::vector<FactoryEntry> entries_;
    std::uint64_t registryRevision_ = 0;
    std::uint64_t listRequest_ = 0;
    std::uint64_t infoRequest_ = 0;
    QHash<QString, std::uint64_t> infoRequests_;
    QSet<QString> unavailable_;
    bool loaded_ = false;
    std::map<QString, ElementInfo> infos_;  // node based: pointers handed out stay valid
    std::map<QString, gps::FactoryDefinition> definitions_;  // one for every info
    QHash<QString, QList<InfoCallback>> pending_;
    QHash<QString, QStringList> compatible_;
};
