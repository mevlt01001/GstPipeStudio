// componentdocumentscontract.h – contract test suite for IComponentDocuments implementations.
#pragma once

#include <QTest>
#include <functional>
#include <memory>

#include "icomponentdocuments.h"
#include "savetarget.h"

namespace contract {

struct ComponentDocumentsCase {
    QString name;
    QString existingId;
    std::function<std::unique_ptr<IComponentDocuments>()> make;
};

inline void runComponentDocumentsContract(const ComponentDocumentsCase& c) {
    auto docs = c.make();
    QVERIFY(docs != nullptr);

    // 1. kind() is non-empty.
    // Contract (studio/componentdocuments/icomponentdocuments.h:15):
    QVERIFY(!docs->kind().isEmpty());

    // 2. documentTarget(id, Open) returns a non-null SaveTarget.
    // Contract (studio/componentdocuments/icomponentdocuments.h:16-17, gui/mainwindow.cpp:573):
    // Opening a component from Explorer expects documentTarget(id, Open) to return a SaveTarget.
    QString err;
    auto target = docs->documentTarget(c.existingId, IComponentDocuments::DocumentAccess::Open, &err);
    QVERIFY2(target != nullptr, qPrintable(err));
}

}  // namespace contract
