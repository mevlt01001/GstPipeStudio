// mcpdocumentcontract.h – characterization contract for McpDocument (grouped by real caller slices).
#pragma once

#include <QObject>
#include <QTest>

#include "imcptool.h"

namespace contract {

inline void runMcpDocumentContract(McpDocument& doc) {
    // 1. Read-only snapshot slice (used by McpServerCore, GetPipelineStateTool, ExportPipelineSoTool, ProbePipelineMetricsTool).
    // Contract (studio/mcptool/imcptool.h:27-30):
    // Exposes plan(), result(), and busy() == !busyReason().isEmpty().
    QCOMPARE(doc.busy(), !doc.busyReason().isEmpty());
    const size_t initialElems = doc.plan().elements.size();
    (void)doc.result();

    // 2. Mutation slice (used by EditPipelineTool).
    // Contract (studio/mcptool/imcptool.h:33-35):
    // applyBatchEdit commits valid changes, rolls back and populates error when change returns false, and niceAlign() is safe.
    {
        QString err;
        const bool ok = doc.applyBatchEdit(
            QStringLiteral("Add test source"),
            [](gps::Graph& g, QString*) { return !g.addElement("videotestsrc").empty(); }, &err);
        QVERIFY2(ok, qPrintable(err));
        QCOMPARE(doc.plan().elements.size(), initialElems + 1);

        QString failErr;
        const bool bad = doc.applyBatchEdit(
            QStringLiteral("Refused edit"),
            [](gps::Graph& g, QString* why) {
                g.addElement("fakesink");
                if (why) *why = QStringLiteral("refused by test");
                return false;
            },
            &failErr);
        QVERIFY(!bad);
        QCOMPARE(failErr, QStringLiteral("refused by test"));
        QCOMPARE(doc.plan().elements.size(), initialElems + 1);

        (void)doc.niceAlign();
    }

    // 3. Validation control slice (used by ValidatePipelineTool).
    // Contract (studio/mcptool/imcptool.h:31-32,38):
    // refresh() triggers validation when idle and notifies onValidated() receivers; disconnecting stops further delivery.
    {
        QVERIFY(QTest::qWaitFor([&] { return !doc.busy(); }, 10000));
        QObject receiver;
        int calls = 0;
        const QMetaObject::Connection conn = doc.onValidated(&receiver, [&](bool) { ++calls; });
        QVERIFY(static_cast<bool>(conn));
        QVERIFY(doc.refresh());
        QVERIFY(QTest::qWaitFor([&] { return calls >= 1; }, 10000));
        QCOMPARE(calls, 1);

        QVERIFY(QTest::qWaitFor([&] { return !doc.busy(); }, 10000));
        QVERIFY(QObject::disconnect(conn));
        QVERIFY(doc.refresh());
        QVERIFY(QTest::qWaitFor([&] { return !doc.updating(); }, 10000));
        QCOMPARE(calls, 1);
    }
}

}  // namespace contract
