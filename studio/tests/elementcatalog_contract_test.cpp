// elementcatalog_contract_test.cpp – runs the ElementCatalog characterization contract against FactoryCatalog.
#include <QtTest>

#include "elementcatalogcontract.h"
#include "factorycatalog.h"

class ElementCatalogContractTest : public QObject {
    Q_OBJECT
private slots:
    void testFactoryCatalog() {
        HelperPaths helpers;
        helpers.binDir = qEnvironmentVariable("GPS_BIN_DIR");
        FactoryCatalog catalog(helpers);
        contract::runElementCatalogContract(catalog);
    }
};

QTEST_MAIN(ElementCatalogContractTest)
#include "elementcatalog_contract_test.moc"
