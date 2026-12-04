// componentprovidercontract.h – contract test suite for ComponentProvider implementations.
#pragma once

#include <QSignalSpy>
#include <QTest>
#include <functional>
#include <memory>

#include "componentprovider.h"
#include "savetarget.h"

namespace contract {

struct ComponentProviderCase {
    QString name;
    QString existingId;
    QString renameTarget;
    bool expectNullDocumentTarget = false;
    bool expectRenameNoSignal = false;
    std::function<std::unique_ptr<ComponentProvider>()> make;
};

inline void runComponentProviderContract(const ComponentProviderCase& c) {
    auto provider = c.make();
    QVERIFY(provider != nullptr);

    // 1. kind(), title(), and emptyHint() are non-empty.
    // Contract (studio/componentprovider/componentprovider.h:47-49):
    // Every provider identifies itself with non-empty kind(), section title(), and emptyHint().
    QVERIFY(!provider->kind().isEmpty());
    QVERIFY(!provider->title().isEmpty());
    QVERIFY(!provider->emptyHint().isEmpty());

    // 2. components() entries carry matching provider ref, non-empty id, and non-empty title.
    // Contract (studio/componentprovider/componentprovider.h:17,50):
    // Every ComponentInfo returned by components() has ref.provider == kind(), non-empty ref.id and title.
    const QList<ComponentInfo> list = provider->components();
    QVERIFY(!list.isEmpty());
    for (const ComponentInfo& info : list) {
        QCOMPARE(info.ref.provider, provider->kind());
        QVERIFY(!info.ref.id.isEmpty());
        QVERIFY(!info.title.isEmpty());
    }

    // 3. peek(id) returns non-empty graph for valid component and empty graph for unknown id.
    // Contract (studio/componentprovider/componentprovider.h:52):
    // peek(id) returns the component's internal Graph, or an empty Graph when id is absent.
    QVERIFY(!provider->peek(c.existingId).empty());
    QVERIFY(provider->peek(QStringLiteral("__nonexistent_component__")).empty());

    // 4. place(graph, id, x, y) succeeds when placementError(id) is empty.
    // Contract (studio/componentprovider/componentprovider.h:51,54):
    // When placementError(id) is empty, place() returns a valid NodeRef and populates graph.
    QCOMPARE(provider->placementError(c.existingId), QString());
    {
        gps::Graph g;
        const auto node = provider->place(g, c.existingId, 10.0, 20.0);
        QVERIFY(node.has_value());
        QVERIFY(!g.empty());
    }

    // 5. documentTarget(id, Open) returns a non-null SaveTarget.
    // Contract (studio/componentprovider/componentprovider.h:58, gui/mainwindow.cpp:573-577):
    // Opening a component from Explorer expects documentTarget(id, Open) to return a SaveTarget.
    {
        QString err;
        auto target = provider->documentTarget(c.existingId, ComponentProvider::DocumentAccess::Open, &err);
        if (c.expectNullDocumentTarget) {
            QEXPECT_FAIL("", "audit §3.2: PluginLibrary inherits default nullptr documentTarget()", Continue);
        }
        QVERIFY(target != nullptr);
    }

    // 6. rename() emits renamed(from, to) upon returning true.
    // Contract (studio/componentprovider/componentprovider.h:65,74):
    // rename() documents "// says renamed()" and open tabs/copies rely on renamed(from, to).
    {
        QSignalSpy renamedSpy(provider.get(), &ComponentProvider::renamed);
        QString newId;
        QString err;
        const bool ok = provider->rename(c.existingId, c.renameTarget, &newId, &err);
        QVERIFY2(ok, qPrintable(err));
        if (c.expectRenameNoSignal) {
            QEXPECT_FAIL("", "audit §3.2: PluginLibrary::rename never emits renamed()", Continue);
        }
        QCOMPARE(renamedSpy.count(), 1);
    }

    // 7. nameError(id, "") rejects empty names with a non-empty reason.
    // Contract (studio/componentprovider/componentprovider.h:64):
    // nameError() returns a non-empty explanation when the wanted name is invalid/empty.
    QVERIFY(!provider->nameError(c.existingId, QString()).isEmpty());
}

}  // namespace contract
