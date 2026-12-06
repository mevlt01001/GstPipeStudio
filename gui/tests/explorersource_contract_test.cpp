// explorersource_contract_test.cpp – runs the ExplorerSource contract against ProjectSection and ComponentSection.
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "explorer.h"
#include "exploreroperations.h"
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

class StubExplorerOperations final : public ExplorerOperations {
public:
    void run(ExplorerAction, const ExplorerEntry&) override {}
    void open(const ExplorerEntry&) override {}
    void popup(const QList<ExplorerAction>&, const ExplorerEntry&, const QPoint&, const Own&) override {}
    QString nameError(const ExplorerEntry&, const QString&) const override { return {}; }
    bool rename(const ExplorerEntry&, const QString&) override { return false; }
    bool remove(const ExplorerEntry&) override { return false; }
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

    void testProjectRetentionInExplorer() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        StubTemplateCatalog catalog;
        Settings settings;
        TemplateLibrary library(catalog, dir.filePath("templates"), dir.filePath("projects.json"));
        StubExplorerOperations ops;
        auto* section = new ProjectSection(library, settings, dir.filePath("projects.json"), nullptr);
        Explorer explorer("Explorer", {section}, ops);

        const QString projDir = dir.filePath("alpha_proj");
        QDir().mkpath(projDir);
        const QString confPath = projDir + "/alpha_proj.conf";
        QFile f(confPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[gstpipestudio]\nversion=1\nname=alpha_proj\n");
        f.close();

        // 1. Front tab's project is shown.
        EditorState withProject;
        withProject.projectConf = confPath;
        explorer.present(withProject);
        QVERIFY(!explorer.idle());

        // 2. Switching to an untitled tab (no projectConf) retains the last shown project.
        EditorState untitled;
        untitled.front = "untitled:1";
        explorer.present(untitled);
        QVERIFY(!explorer.idle());

        // 3. Removing the folder with no open tab from it clears the retained project.
        QVERIFY(QDir(projDir).removeRecursively());
        explorer.refresh();
        QVERIFY(explorer.idle());
    }
};

QTEST_MAIN(ExplorerSourceContractTest)
#include "explorersource_contract_test.moc"
