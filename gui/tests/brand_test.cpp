// brand_test.cpp – verifies Brand::appIcon/logo/animationPath self-initialize without Theme or MainWindow.
#include <QFile>
#include <QtTest>

#include "brand.h"

class BrandTest : public QObject {
    Q_OBJECT
private slots:
    void selfInitializesInCleanProcess() {
        const QIcon icon = Brand::appIcon();
        QVERIFY(!icon.isNull());
        QVERIFY(!icon.pixmap(16, 16).isNull());

        const QPixmap logo = Brand::logo(22);
        QVERIFY(!logo.isNull());
        QCOMPARE(logo.size(), QSize(22, 22));

        const QString anim = Brand::animationPath();
        QVERIFY(QFile::exists(anim));
    }
};

QTEST_MAIN(BrandTest)
#include "brand_test.moc"
