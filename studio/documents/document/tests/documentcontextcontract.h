// documentcontextcontract.h – characterization contract for DocumentContext (grouped by real caller slices).
#pragma once

#include <QSignalSpy>
#include <QTest>

#include "documentcontext.h"

namespace contract {

inline void runDocumentContextContract(DocumentContext& ctx) {
    // 1. Config & backup slice (used by DocumentSession, ValidationSession).
    // Contract (studio/documents/document/documentcontext.h:25-26,32):
    // Exposes positive DocumentTiming, HelperPaths, and a live BackupStore reference.
    QVERIFY(ctx.timing().validationDebounceMs > 0);
    QVERIFY(ctx.timing().validationTimeoutMs > 0);
    QVERIFY(ctx.timing().backupDelayMs > 0);
    (void)ctx.helpers().binDir;
    (void)ctx.backups().find(QStringLiteral("__nonexistent__"));

    // 2. Catalog & component providers slice (used by Controller, Flows).
    // Contract (studio/documents/document/documentcontext.h:27-31):
    // Provides ElementCatalog&, TemplateStore&, non-empty providers(), and provider(kind) lookup.
    (void)ctx.catalog().loaded();
    QCOMPARE(ctx.library().plan(QStringLiteral("__missing_template__")), nullptr);
    (void)ctx.library().directory();
    const QList<ComponentProvider*> provs = ctx.providers();
    QVERIFY(!provs.isEmpty());
    for (ComponentProvider* p : provs) {
        QVERIFY(p != nullptr);
        QCOMPARE(ctx.provider(p->kind()), p);
    }
    QCOMPARE(ctx.provider(QStringLiteral("__missing_provider__")), nullptr);

    // 3. View preferences slice (used by CanvasScene, Controller).
    // Contract (studio/documents/document/documentcontext.h:35-37):
    // Exposes autoAlign(), connectedMove(), and linkStyle() without mutating state.
    (void)ctx.autoAlign();
    (void)ctx.connectedMove();
    const layout::Routing routing = ctx.linkStyle();
    QVERIFY(routing == layout::Routing::Curves || routing == layout::Routing::RightAngles);

    // 4. Environment check slice (used by Document, Controller).
    // Contract (studio/documents/document/documentcontext.h:40-44):
    // describeEnvironment() populates SupportInfo and checkEnvironment() eventually emits environmentChecked().
    SupportInfo info;
    ctx.describeEnvironment(info);
    QSignalSpy checkedSpy(&ctx, &DocumentContext::environmentChecked);
    ctx.checkEnvironment();
    QVERIFY(QTest::qWaitFor([&] { return checkedSpy.count() >= 1; }, 10000));
    QVERIFY(!checkedSpy.at(0).at(0).toString().isEmpty());
}

}  // namespace contract
