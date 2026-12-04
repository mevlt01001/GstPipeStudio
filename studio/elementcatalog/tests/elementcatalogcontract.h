// elementcatalogcontract.h – characterization contract for ElementCatalog (grouped by real caller slices).
#pragma once

#include <QObject>
#include <QSignalSpy>
#include <QTest>
#include <memory>

#include "elementcatalog.h"

namespace contract {

inline void runElementCatalogContract(ElementCatalog& catalog, const QString& knownFactory = QStringLiteral("videotestsrc")) {
    // 1. Load & read-only cache slice (used by DocumentViews, SearchElementsTool, Controller).
    // Contract (studio/elementcatalog/elementcatalog.h:24-33,45):
    // load() populates entries() and emits ready(), entry() finds known factories, info() is nullptr before fetch.
    if (!catalog.loaded()) {
        QSignalSpy readySpy(&catalog, &ElementCatalog::ready);
        catalog.load();
        QVERIFY(QTest::qWaitFor([&] { return catalog.loaded(); }, 10000));
        QVERIFY(readySpy.count() >= 1);
    }
    QVERIFY(!catalog.entries().empty());
    QVERIFY(catalog.entry(knownFactory) != nullptr);
    QCOMPARE(catalog.entry(QStringLiteral("__nonexistent_factory__")), nullptr);
    QCOMPARE(catalog.info(knownFactory), nullptr);
    (void)catalog.traits()(knownFactory.toStdString());

    // 2. Async fetch & compatibility slice (used by Flows, Controller, InspectElementTool, EditPipelineTool).
    // Contract (studio/elementcatalog/elementcatalog.h:35-42,47):
    // missing() lists unfetched factories, fetchInfo() emits infoArrived() and populates info()/definition()/forEachInfo().
    gps::Graph g;
    g.addElement(knownFactory.toStdString());
    const QStringList miss = catalog.missing(g);
    QVERIFY(miss.contains(knownFactory));

    {
        QSignalSpy arrivedSpy(&catalog, &ElementCatalog::infoArrived);
        QObject ctx;
        const ElementInfo* fetched = nullptr;
        bool done = false;
        catalog.fetchInfo(knownFactory, &ctx, [&](const ElementInfo* info) {
            fetched = info;
            done = true;
        });
        QVERIFY(QTest::qWaitFor([&] { return done; }, 10000));
        QVERIFY(fetched != nullptr);
        QCOMPARE(catalog.info(knownFactory), fetched);
        QVERIFY(catalog.definition(knownFactory) != nullptr);
        QVERIFY(arrivedSpy.count() >= 1);

        int seen = 0;
        catalog.forEachInfo([&](const QString& name, const ElementInfo&) {
            if (name == knownFactory) ++seen;
        });
        QCOMPARE(seen, 1);
    }

    // Cached fetchInfo() completes immediately; unknown factory yields nullptr.
    {
        QObject ctx;
        bool syncDone = false;
        catalog.fetchInfo(knownFactory, &ctx, [&](const ElementInfo* info) { syncDone = (info != nullptr); });
        QVERIFY(syncDone);

        bool unknownDone = false;
        const ElementInfo* unknownInfo = reinterpret_cast<const ElementInfo*>(1);
        catalog.fetchInfo(QStringLiteral("__nonexistent_factory__"), &ctx, [&](const ElementInfo* info) {
            unknownInfo = info;
            unknownDone = true;
        });
        QVERIFY(QTest::qWaitFor([&] { return unknownDone; }, 10000));
        QCOMPARE(unknownInfo, nullptr);
    }

    // Destroyed QObject context cancels callback delivery safely.
    {
        auto victim = std::make_unique<QObject>();
        bool called = false;
        catalog.fetchCompatible(QStringLiteral("video/x-raw"), victim.get(),
                                [&](const QStringList&) { called = true; });
        victim.reset();
        QTest::qWait(50);
        QVERIFY(!called);
    }

    // Live fetchCompatible returns without crashing.
    {
        QObject ctx;
        bool done = false;
        QStringList compat;
        catalog.fetchCompatible(QStringLiteral("video/x-raw"), &ctx, [&](const QStringList& names) {
            compat = names;
            done = true;
        });
        QVERIFY(QTest::qWaitFor([&] { return done; }, 10000));
    }
}

}  // namespace contract
