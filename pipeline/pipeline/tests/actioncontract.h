// actioncontract.h – contract test suite for gps::IAction implementations.
#pragma once

#include <QTest>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "pipeline.h"

namespace contract {

struct ActionCase {
    QString name;
    std::function<std::unique_ptr<gps::Pipeline>()> makePipeline;
    std::function<std::unique_ptr<gps::IAction>(const gps::Graph&)> makeValid;
    std::function<std::unique_ptr<gps::IAction>(const gps::Graph&)> makeUnavailable;
};

inline std::vector<std::pair<double, double>> elementPositions(const gps::Graph& g) {
    std::vector<std::pair<double, double>> out;
    out.reserve(g.elements.size());
    for (const gps::Element& e : g.elements) out.emplace_back(e.x, e.y);
    return out;
}

inline std::string normalizedConf(gps::Graph g) {
    // Contract (docs/architecture/README.md:82, pipeline/conf/conf.cpp:263):
    // IDs are not recycled by undo, so nextId advances monotonically; compare topology with nextId normalized.
    g.nextId = 0;
    return g.toConf();
}

inline void runActionContract(const ActionCase& c) {
    // 1. unavailableReason(graph) is side-effect-free and non-empty reason aborts execute() cleanly.
    // Contract (pipeline/pipeline/pipeline.h:56-57, pipeline/pipeline/pipeline.cpp:192-200):
    // When unavailableReason(graph) is non-empty, GraphEditor::execute() returns false with error,
    // leaving graph.toConf(), positions, and revision unchanged.
    if (c.makeUnavailable) {
        auto p = c.makePipeline();
        const std::string beforeConf = p->graph().toConf();
        const auto beforePos = elementPositions(p->graph());
        const auto beforeRev = p->lastChange().revision;
        auto act = c.makeUnavailable(p->graph());
        QVERIFY(act != nullptr);
        const std::string reason = act->unavailableReason(p->graph());
        QVERIFY(!reason.empty());
        QCOMPARE(p->graph().toConf(), beforeConf);

        std::string err;
        QVERIFY(!p->editor().execute(*act, &err));
        QVERIFY(!err.empty());
        QCOMPARE(p->graph().toConf(), beforeConf);
        QCOMPARE(elementPositions(p->graph()), beforePos);
        QCOMPARE(p->lastChange().revision, beforeRev);
    }

    // 2. Valid action executes, undo() restores exact initial Graph, and redo() restores executed Graph.
    // Contract (pipeline/pipeline/pipeline.h:55-57,74-80, pipeline/pipeline/pipeline.cpp:192-211):
    // A valid IAction committed via GraphEditor supports round-trip do -> undo -> redo equality
    // across both serialized topology (toConf) and element coordinates (x, y).
    {
        auto p = c.makePipeline();
        const std::string initialConf = normalizedConf(p->graph());
        const auto initialPos = elementPositions(p->graph());
        auto act = c.makeValid(p->graph());
        QVERIFY(act != nullptr);
        QCOMPARE(act->unavailableReason(p->graph()), std::string());

        std::string err;
        QVERIFY2(p->editor().execute(*act, &err), err.c_str());
        const std::string afterConf = normalizedConf(p->graph());
        const auto afterPos = elementPositions(p->graph());
        QVERIFY(afterConf != initialConf || afterPos != initialPos);

        QVERIFY(p->editor().undo());
        QCOMPARE(normalizedConf(p->graph()), initialConf);
        QCOMPARE(elementPositions(p->graph()), initialPos);

        QVERIFY(p->editor().redo());
        QCOMPARE(normalizedConf(p->graph()), afterConf);
        QCOMPARE(elementPositions(p->graph()), afterPos);
    }
}

}  // namespace contract
