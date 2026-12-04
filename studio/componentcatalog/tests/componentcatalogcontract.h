// componentcatalogcontract.h – contract test suite for ComponentCatalog implementations.
#pragma once

#include <QTest>
#include <functional>
#include <memory>

#include "componentcatalog.h"

namespace contract {

struct ComponentCatalogCase {
    QString name;
    QString existingId;
    std::function<std::unique_ptr<ComponentCatalog>()> make;
};

inline void runComponentCatalogContract(const ComponentCatalogCase& c) {
    auto catalog = c.make();
    QVERIFY(catalog != nullptr);

    // 1. kind(), title(), and emptyHint() are non-empty.
    // Contract (studio/componentcatalog/componentcatalog.h:39-41):
    // Every catalog identifies itself with non-empty kind(), section title(), and emptyHint().
    QVERIFY(!catalog->kind().isEmpty());
    QVERIFY(!catalog->title().isEmpty());
    QVERIFY(!catalog->emptyHint().isEmpty());

    // 2. components() entries carry matching catalog kind, non-empty id, and non-empty title.
    // Contract (studio/componentcatalog/componentcatalog.h:14,42):
    // Every ComponentInfo returned by components() has ref.provider == kind(), non-empty ref.id and title.
    const QList<ComponentInfo> list = catalog->components();
    QVERIFY(!list.isEmpty());
    for (const ComponentInfo& info : list) {
        QCOMPARE(info.ref.provider, catalog->kind());
        QVERIFY(!info.ref.id.isEmpty());
        QVERIFY(!info.title.isEmpty());
    }

    // 3. peek(id) returns non-empty graph for valid component and empty graph for unknown id.
    // Contract (studio/componentcatalog/componentcatalog.h:44):
    // peek(id) returns the component's internal Graph, or an empty Graph when id is absent.
    QVERIFY(!catalog->peek(c.existingId).empty());
    QVERIFY(catalog->peek(QStringLiteral("__nonexistent_component__")).empty());

    // 4. place(graph, id, x, y) succeeds when placementError(id) is empty.
    // Contract (studio/componentcatalog/componentcatalog.h:43,46):
    // When placementError(id) is empty, place() returns a valid NodeRef and populates graph.
    QCOMPARE(catalog->placementError(c.existingId), QString());
    {
        gps::Graph g;
        const auto node = catalog->place(g, c.existingId, 10.0, 20.0);
        QVERIFY(node.has_value());
        QVERIFY(!g.empty());
    }
}

}  // namespace contract
