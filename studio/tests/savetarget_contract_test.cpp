// savetarget_contract_test.cpp – runs the SaveTarget contract against UntitledTarget, ProjectConfTarget, and LibraryTemplateTarget.
#include <QTemporaryDir>
#include <QtTest>

#include "projecttarget.h"
#include "savetarget.h"
#include "savetargetcontract.h"
#include "settings.h"
#include "templatelibrary.h"

namespace {

class StubTemplateCatalog final : public ITemplateCatalog {
public:
    bool loaded() const override { return true; }
    QStringList missing(const gps::Graph&) const override { return {}; }
    bool installed(const QString&) const override { return true; }
    const gps::FactoryDefinition* definition(const QString&) const override { return nullptr; }
    void describe(const QStringList&) override {}
};

}  // namespace

class SaveTargetContractTest : public QObject {
    Q_OBJECT
private slots:
    void testSaveTargets_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("UntitledTarget") << QString("untitled");
        QTest::newRow("ProjectConfTarget") << QString("project");
        QTest::newRow("LibraryTemplateTarget") << QString("template");
    }

    void testSaveTargets() {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        StubTemplateCatalog catalog;
        Settings settings;
        std::unique_ptr<TemplateLibrary> lib;

        contract::SaveTargetCase c;
        c.name = kind;
        if (kind == "untitled") {
            c.expectWriteFails = true;
            c.expectNoFileAfterWrite = true;
            c.make = [] { return std::make_unique<UntitledTarget>(1); };
        } else if (kind == "project") {
            const QString confPath = dir.filePath("proj/main.conf");
            const QString templatesDir = dir.filePath("templates");
            const QString regFile = dir.filePath("projects.json");
            c.make = [&, confPath, templatesDir, regFile] {
                return std::make_unique<ProjectConfTarget>(confPath, templatesDir, regFile, &settings);
            };
        } else {
            lib = std::make_unique<TemplateLibrary>(catalog, dir.filePath("templates"), dir.filePath("projects.json"));
            c.make = [&] { return std::make_unique<LibraryTemplateTarget>("MyTemplate", *lib); };
        }
        contract::runSaveTargetContract(c);
    }
};

QTEST_MAIN(SaveTargetContractTest)
#include "savetarget_contract_test.moc"
