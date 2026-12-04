// componentlibrarycontract.h – contract test suite for IComponentLibrary implementations.
#pragma once

#include <QObject>
#include <QTest>
#include <functional>
#include <memory>

#include "icomponentlibrary.h"

namespace contract {

struct ComponentLibraryCase {
    QString name;
    QString existingId;
    QString renameTarget;
    bool expectRenameNoSignal = false;
    std::function<std::unique_ptr<IComponentLibrary>()> make;
};

inline void runComponentLibraryContract(const ComponentLibraryCase& c) {
    auto library = c.make();
    QVERIFY(library != nullptr);

    // 1. kind() is non-empty.
    // Contract (studio/componentlibrary/icomponentlibrary.h:28):
    QVERIFY(!library->kind().isEmpty());

    // 2. nameError(id, "") rejects empty names with a non-empty reason.
    // Contract (studio/componentlibrary/icomponentlibrary.h:32):
    // nameError() returns a non-empty explanation when the wanted name is invalid/empty.
    QVERIFY(!library->nameError(c.existingId, QString()).isEmpty());

    // 3. rename() notifies onRenamed(from, to) upon returning true.
    // Contract (studio/componentlibrary/icomponentlibrary.h:33,39):
    // rename() notifies lifetime-bound observers so open tabs and template copies follow.
    {
        QObject context;
        int notified = 0;
        library->onRenamed(&context, [&](const QString&, const QString&) { ++notified; });
        QString newId;
        QString err;
        const bool ok = library->rename(c.existingId, c.renameTarget, &newId, &err);
        QVERIFY2(ok, qPrintable(err));
        if (c.expectRenameNoSignal) {
            QEXPECT_FAIL("", "audit §3.2: PluginLibrary::rename never emits renamed()", Continue);
        }
        QCOMPARE(notified, 1);
    }
}

}  // namespace contract
