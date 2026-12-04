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
    std::function<std::unique_ptr<gps::IExecutionBackend>()> make;
    std::function<gps::ExecutionPlan(int ticket)> makePlan;
    // Called after execute() returns if the backend is a manual test double (e.g. DeferredBackend).
    std::function<void(gps::IExecutionBackend&)> drive;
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
        // Completion may run synchronously inside execute() or later on the owner's thread (pipeline.h:38-39).
        backend->execute(plan, [&](const gps::ExecutionResult& r) {
            ++calls;
            gotTicket = r.ticket;
        });
        if (c.drive) c.drive(*backend);
        QVERIFY(QTest::qWaitFor([&] { return calls >= 1; }, 5000));
        QTest::qWait(50);  // a second, late Completion would arrive here
        QCOMPARE(calls, 1);
        QVERIFY(gotTicket == plan.ticket());
    }

    // 2. cancel() triggers Completion once (status "cancelled") without duplicate completions.
    // Contract (studio/documents/document/validation/execute/executionbackend.cpp:61-69, validationsession.cpp:54-60):
    // Calling cancel() on an active run ensures Completion is invoked once and never twice.
    {
        auto backend = c.make();
        const gps::ExecutionPlan plan = c.makePlan ? c.makePlan(2) : defaultExecutionPlan(2);
        int calls = 0;
        backend->execute(plan, [&](const gps::ExecutionResult&) { ++calls; });
        backend->cancel();
        QVERIFY(QTest::qWaitFor([&] { return calls >= 1; }, 3000));
        QTest::qWait(50);
        QCOMPARE(calls, 1);
    }

    // 3. ExecutionCoordinator ignores stale completions when a second plan supersedes the first.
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
        bool secondStarted = false;
        int latestCalls = 0;
        int staleAfterSecond = 0;
        auto done = [&](const gps::ExecutionResult& r) {
            if (r.ticket.run == 2) ++latestCalls;
            else if (secondStarted) ++staleAfterSecond;
        };
        coord.start(done);
        secondStarted = true;
        coord.start(done);
        if (c.drive) c.drive(*backend);
        QVERIFY(QTest::qWaitFor([&] { return latestCalls >= 1; }, 5000));
        QTest::qWait(50);
        QCOMPARE(latestCalls, 1);
        QCOMPARE(staleAfterSecond, 0);
    }
}

}  // namespace contract
