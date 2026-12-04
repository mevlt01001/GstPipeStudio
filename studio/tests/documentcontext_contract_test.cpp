// documentcontext_contract_test.cpp – runs the DocumentContext characterization contract against AppServices.
#include <QTemporaryDir>
#include <QtTest>

#include "appservices.h"
#include "documentcontextcontract.h"

class DocumentContextContractTest : public QObject {
    Q_OBJECT
private slots:
    void testAppServices() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StudioConfig cfg;
        cfg.paths = AppPaths::under(dir.path(), dir.path());
        cfg.helpers.binDir = qEnvironmentVariable("GPS_BIN_DIR");
        Settings settings;
        AppServices services(cfg, settings);
        contract::runDocumentContextContract(services);
    }
};

QTEST_MAIN(DocumentContextContractTest)
#include "documentcontext_contract_test.moc"
