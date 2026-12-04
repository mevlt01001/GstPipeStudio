// explorersourcecontract.h – contract test suite for ExplorerSource implementations.
#pragma once

#include <QTest>
#include <functional>
#include <memory>

#include "explorersource.h"

namespace contract {

struct ExplorerSourceCase {
    QString name;
    EditorState activeEditor;
    bool expectLocationSideEffect = false;
    std::function<std::unique_ptr<ExplorerSource>()> make;
};

inline void runExplorerSourceContract(const ExplorerSourceCase& c) {
    auto source = c.make();
    QVERIFY(source != nullptr);

    // 1. id() and emptyHint() are non-empty.
    // Contract (gui/explorer/base/source/explorersource.h:31,35):
    // Every ExplorerSource provides a non-empty id() and emptyHint().
    QVERIFY(!source->id().isEmpty());
    QVERIFY(!source->emptyHint().isEmpty());

    // 2. header(editor) returns a Section entry matching source->id() with non-empty name.
    // Contract (gui/explorer/base/source/explorersource.h:31-32,45):
    // header() builds the section header row with kind == Section, origin == id(), and non-empty name.
    const ExplorerEntry hdr = source->header(c.activeEditor);
    QCOMPARE(hdr.kind, ExplorerEntry::Kind::Section);
    QCOMPARE(hdr.origin, source->id());
    QVERIFY(!hdr.name.isEmpty());

    // 3. entries(editor) returns rows whose origin == id() and name is non-empty.
    // Contract (gui/explorer/base/source/explorersource.h:31,34):
    // Every row in entries() carries its owning source's id() in origin and a non-empty display name.
    const QList<ExplorerEntry> rows = source->entries(c.activeEditor);
    QVERIFY(!rows.isEmpty());
    for (const ExplorerEntry& row : rows) {
        QCOMPARE(row.origin, source->id());
        QVERIFY(!row.name.isEmpty());
    }

    // 4. actions(header) is non-empty and actions(row) is safe for every entry.
    // Contract (gui/explorer/base/source/explorersource.h:46,55-56):
    // Section headers expose at least one section action (e.g. Refresh) and rows return valid action lists.
    QVERIFY(!source->actions(hdr).isEmpty());
    for (const ExplorerEntry& row : rows) {
        (void)source->actions(row);
    }

    // 5. When idle(emptyEditor) is true, idleActions() is non-empty.
    // Contract (gui/explorer/base/source/explorersource.h:41-42):
    // An idle section offers idleActions() for the user to open or create content.
    {
        auto fresh = c.make();
        const EditorState emptyEditor{};
        if (fresh->idle(emptyEditor)) {
            QVERIFY(!fresh->idleActions().isEmpty());
        }
    }

    // 6. const location(editor) does not leak state from a previous EditorState into an empty EditorState.
    // Contract (gui/explorer/base/source/explorersource.h:39, explorersource.cpp:136-145):
    // A const query method should depend only on its EditorState argument without mutating hidden state.
    {
        auto fresh = c.make();
        (void)fresh->location(c.activeEditor);
        const QString afterEmpty = fresh->location(EditorState{});
        if (c.expectLocationSideEffect) {
            QEXPECT_FAIL("", "audit §3.2: ProjectSection::location mutates mutable folder_ inside const method",
                         Continue);
        }
        QVERIFY(afterEmpty.isEmpty());
    }
}

}  // namespace contract
