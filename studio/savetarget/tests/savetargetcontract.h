// savetargetcontract.h – contract test suite for SaveTarget implementations.
#pragma once

#include <QFileInfo>
#include <QTest>
#include <functional>
#include <memory>

#include "graph.h"
#include "savetarget.h"

namespace contract {

struct SaveTargetCase {
    QString name;
    bool expectWriteFails = false;
    bool expectNoFileAfterWrite = false;
    std::function<std::unique_ptr<SaveTarget>()> make;
    std::function<gps::Graph()> makePlan;
};

inline gps::Graph defaultSaveTargetPlan() {
    gps::Graph g;
    g.name = "contract_plan";
    const std::string src = g.addSource("videotestsrc");
    const std::string sink = g.addAfter(src, "src", "fakesink", "sink");
    Q_UNUSED(sink);
    return g;
}

inline void runSaveTargetContract(const SaveTargetCase& c) {
    auto target = c.make();
    QVERIFY(target != nullptr);

    // 1. title() is non-empty and sessionKey() has "<kind>:<value>" form.
    // Contract (studio/savetarget/savetarget.h:18,20,30-33):
    // Every SaveTarget provides a non-empty tab title and a "<kind>:<value>" sessionKey.
    const QString title = target->title();
    const QString key = target->sessionKey();
    QVERIFY(!title.isEmpty());
    QVERIFY(!SaveTarget::kindOf(key).isEmpty());
    QVERIFY(!SaveTarget::valueOf(key).isEmpty());

    // 2. path().isEmpty() matches needsDestination().
    // Contract (studio/savetarget/savetarget.h:19,21, gui/documenttabs.cpp:165,179):
    // Untitled targets need a destination and have an empty path; bound targets have a non-empty path.
    QCOMPARE(target->path().isEmpty(), target->needsDestination());

    // 3. write(plan) succeeds for a valid graph.
    // Contract (studio/savetarget/savetarget.h:28):
    // SaveTarget::write persists the given plan and returns SaveResult{ok=true}.
    const gps::Graph plan = c.makePlan ? c.makePlan() : defaultSaveTargetPlan();
    const SaveResult res = target->write(plan);
    if (c.expectWriteFails) {
        QEXPECT_FAIL("", "audit §3.2: UntitledTarget::write unconditionally fails", Continue);
    }
    QVERIFY2(res.ok, qPrintable(res.error));

    // 4. After a successful write(plan), path() exists on disk.
    // Contract (gui/documenttabs.cpp:179):
    // Reopen and disk-tracking callers assume a written SaveTarget's path() exists on disk.
    if (c.expectNoFileAfterWrite) {
        QEXPECT_FAIL("", "audit §3.2: UntitledTarget has no backing file after write()", Continue);
    }
    QVERIFY(QFileInfo::exists(target->path()));

    // 5. opened() is safe and idempotent.
    // Contract (studio/savetarget/savetarget.h:27):
    // opened() can be called repeatedly without error or crashing.
    target->opened();
    target->opened();
}

}  // namespace contract
