// explorersource_contract_test.cpp – runs the ExplorerSource contract against ProjectSection and ComponentSection.
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "explorersourcecontract.h"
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

class ExplorerSourceContractTest : public QObject {
    Q_OBJECT
private slots:
    void testSources_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("ProjectSection") << QString("project");
        QTest::newRow("ComponentSection") << QString("component");
    }

    void testSources() {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        StubTemplateCatalog catalog;
        Settings settings;
        TemplateLibrary library(catalog, dir.filePath("templates"), dir.filePath("projects.json"));

        contract::ExplorerSourceCase c;
        c.name = kind;
        if (kind == "project") {
            const QString projDir = dir.filePath("demo_proj");
            QDir().mkpath(projDir);
            const QString confPath = projDir + "/demo_proj.conf";
            QFile f(confPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[gstpipestudio]\nversion=1\nname=demo_proj\n");
            f.close();

            c.activeEditor.projectConf = confPath;
            c.expectLocationSideEffect = true;
            c.make = [&] {
                return std::make_unique<ProjectSection>(library, settings, dir.filePath("projects.json"), nullptr);
            };
        } else {
            gps::Graph g;
            const std::string src = g.addSource("videotestsrc");
            g.addAfter(src, "src", "fakesink", "sink");
            QVERIFY(library.save("SampleTemplate", g).ok);

            c.make = [&] { return std::make_unique<ComponentSection>(library, library, nullptr); };
        }
        contract::runExplorerSourceContract(c);
    }
};

QTEST_MAIN(ExplorerSourceContractTest)
#include "explorersource_contract_test.moc"
