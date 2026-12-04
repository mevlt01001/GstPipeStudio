// executionbackendcontract.h – contract test suite for gps::IExecutionBackend implementations.
#pragma once

#include <QEventLoop>
#include <QTest>
#include <QTimer>
#include <functional>
#include <memory>

#include "pipeline.h"

namespace contract {

struct ExecutionBackendCase {
    QString name;
    bool expectSyncExecute = false;
    bool expectCancelSilent = false;
    std::function<std::unique_ptr<gps::IExecutionBackend>()> make;
    std::function<gps::ExecutionPlan(int ticket)> makePlan;
    // Called after execute() returns if the backend is a manual test double (e.g. DeferredBackend).
    std::function<void(gps::IExecutionBackend&)> drive;
    std::function<void(gps::IExecutionBackend&)> driveCancel;
};

inline gps::ExecutionPlan defaultExecutionPlan(int ticket, const gps::TraitsFn& traits = {}) {
    gps::Pipeline p("pipeline", traits);
    auto& g = p.editor().begin();
    const std::string src = g.addElement("videotestsrc", {{"num-buffers", "2"}});
    const std::string sink = g.addElement("fakesink");
    g.linkExisting(src, "src", sink, "sink");
    p.editor().commit();
    return p.executionPlan(ticket);
}

inline void runExecutionBackendContract(const ExecutionBackendCase& c) {
    // 1. execute() invokes Completion exactly once with matching ticket.
    // Contract (pipeline/pipeline/pipeline.h:44, pipeline/pipeline/pipeline.cpp:234-245):
    // execute(plan, done) calls done once with a result whose ticket matches plan.ticket().
    {
        auto backend = c.make();
        QVERIFY(backend != nullptr);
        const gps::ExecutionPlan plan = c.makePlan ? c.makePlan(1) : defaultExecutionPlan(1);
        int calls = 0;
        gps::ExecutionTicket gotTicket{};
        bool returned = false;
        bool doneBeforeReturn = false;
        backend->execute(plan, [&](const gps::ExecutionResult& r) {
            ++calls;
            gotTicket = r.ticket;
            if (!returned) doneBeforeReturn = true;
        });
        returned = true;
        if (c.drive) c.drive(*backend);
        QVERIFY(QTest::qWaitFor([&] { return calls >= 1; }, 5000));
        QCOMPARE(calls, 1);
        QVERIFY(gotTicket == plan.ticket());

        // 2. execute() completes asynchronously after returning to the caller.
        // Contract (studio/documents/document/validation/execute/executionbackend.cpp:19-20, pipeline.cpp:238-245):
        // Backends post completion asynchronously rather than calling done synchronously inside execute().
        if (c.expectSyncExecute) {
            QEXPECT_FAIL("", "audit §3.2: GstEngine::execute completes synchronously on calling thread", Continue);
        }
        QVERIFY(!doneBeforeReturn);
    }

    // 3. cancel() triggers Completion once (status "cancelled") without duplicate completions.
    // Contract (studio/documents/document/validation/execute/executionbackend.cpp:61-69, validationsession.cpp:54-60):
    // Calling cancel() on an active run ensures Completion is invoked once and never twice.
    {
        auto backend = c.make();
        const gps::ExecutionPlan plan = c.makePlan ? c.makePlan(2) : defaultExecutionPlan(2);
        int calls = 0;
        backend->execute(plan, [&](const gps::ExecutionResult&) { ++calls; });
        backend->cancel();
        if (c.driveCancel) c.driveCancel(*backend);
        const bool finished = QTest::qWaitFor([&] { return calls >= 1; }, 3000);
        if (c.expectCancelSilent) {
            QEXPECT_FAIL("", "audit §3.2: DeferredBackend cancel() does not invoke Completion", Continue);
        }
        QVERIFY(finished && calls == 1);
    }

    // 4. ExecutionCoordinator ignores stale completions when a second plan supersedes the first.
    // Contract (pipeline/pipeline/pipeline.cpp:229-250):
    // Superseding or re-entering execute() via ExecutionCoordinator applies only the latest ticket.
    {
        auto backend = c.make();
        gps::TraitsFn traits = [](const std::string& f) { return gps::FactoryTraits{f == "videotestsrc"}; };
        gps::Pipeline pipeline("pipeline", traits);
        {
            auto& g = pipeline.editor().begin();
            const std::string src = g.addElement("videotestsrc", {{"num-buffers", "2"}});
            const std::string sink = g.addElement("fakesink");
            g.linkExisting(src, "src", sink, "sink");
            QVERIFY(pipeline.editor().commit());
        }
        gps::ExecutionCoordinator coord(pipeline, *backend);
        int doneCalls = 0;
        gps::ExecutionTicket lastTicket{};
        coord.start([&](const gps::ExecutionResult& r) {
            ++doneCalls;
            lastTicket = r.ticket;
        });
        coord.start([&](const gps::ExecutionResult& r) {
            ++doneCalls;
            lastTicket = r.ticket;
        });
        if (c.drive) c.drive(*backend);
        QVERIFY(QTest::qWaitFor([&] { return doneCalls >= 1; }, 5000));
        QVERIFY(lastTicket.run >= 2);
    }
}

}  // namespace contract
