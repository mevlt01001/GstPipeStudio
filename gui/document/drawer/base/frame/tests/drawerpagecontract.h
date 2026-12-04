// drawerpagecontract.h – contract test suite for DrawerPage implementations.
#pragma once

#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <functional>
#include <memory>

#include "drawer.h"

namespace contract {

struct DrawerPageCase {
    QString name;
    bool expectFocusSearchIgnored = false;
    std::function<std::unique_ptr<DrawerPage>()> make;
};

inline void runDrawerPageContract(const DrawerPageCase& c) {
    auto page = c.make();
    QVERIFY(page != nullptr);

    // 1. primary() returns a non-null QPushButton* created via addFooter().
    // Contract (gui/document/drawer/base/frame/drawer.h:16,22,30-34):
    // Every DrawerPage builds a footer with a non-null primary() action button.
    QVERIFY(page->primary() != nullptr);

    // 2. focusFirst() runs safely when the page is shown and focuses a child if focusable.
    // Contract (gui/document/drawer/base/frame/drawer.h:23, drawer.cpp:98):
    // Drawer calls page->focusFirst() when presenting the page.
    page->show();
    QVERIFY(QTest::qWaitForWindowExposed(page.get(), 2000));
    page->focusFirst();
    QCoreApplication::processEvents();

    // 3. Pages containing a search QLineEdit focus it on focusSearch().
    // Contract (gui/document/drawer/base/frame/drawer.h:24, drawer.cpp:108, gui/mainwindow.cpp:795):
    // Calling focusSearch() focuses the page's search QLineEdit when one exists.
    if (auto* search = page->findChild<QLineEdit*>()) {
        // Only check pages that actually expose a search box (objectName or placeholder or Picker/PropertyPage).
        if (search->placeholderText().contains("Filter", Qt::CaseInsensitive) ||
            search->placeholderText().contains("Search", Qt::CaseInsensitive)) {
            page->primary()->setFocus();
            QCoreApplication::processEvents();
            page->focusSearch();
            QCoreApplication::processEvents();
            if (c.expectFocusSearchIgnored) {
                QEXPECT_FAIL("", "audit §3.2: PropertyPage has search_ QLineEdit but does not override focusSearch()",
                             Continue);
            }
            QVERIFY(search->hasFocus());
        }
    }

    // 4. Clicking the Cancel button emits cancelled().
    // Contract (gui/document/drawer/base/frame/drawer.h:16,27,30):
    // addFooter() wires a Cancel button that emits DrawerPage::cancelled().
    QSignalSpy cancelledSpy(page.get(), &DrawerPage::cancelled);
    QPushButton* cancelBtn = nullptr;
    for (QPushButton* b : page->findChildren<QPushButton*>()) {
        if (b->text().contains("Cancel", Qt::CaseInsensitive)) {
            cancelBtn = b;
            break;
        }
    }
    QVERIFY(cancelBtn != nullptr);
    cancelBtn->click();
    QCOMPARE(cancelledSpy.count(), 1);
}

}  // namespace contract
