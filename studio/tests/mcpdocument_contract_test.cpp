// mcpdocument_contract_test.cpp – runs the McpDocument characterization contract against Controller.
#include <QTemporaryDir>
#include <QtTest>

#include "appservices.h"
#include "controller.h"
#include "mcpdocumentcontract.h"

class McpDocumentContractTest : public QObject {
    Q_OBJECT
private slots:
    void testController() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StudioConfig cfg;
        cfg.paths = AppPaths::under(dir.path(), dir.path());
        cfg.helpers.binDir = qEnvironmentVariable("GPS_BIN_DIR");
        Settings settings;
        AppServices services(cfg, settings);
        services.catalog().load();
        QVERIFY(QTest::qWaitFor([&] { return services.catalog().loaded(); }, 10000));

        Controller controller(services);
        controller.setUpdateTimeoutMs(5000);
        contract::runMcpDocumentContract(controller);
    }
};

QTEST_MAIN(McpDocumentContractTest)
#include "mcpdocument_contract_test.moc"
