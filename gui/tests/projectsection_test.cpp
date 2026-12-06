// projectsection_test.cpp – checks which project folder the Explorer's project section shows as the front tab changes.
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "explorer.h"
#include "exploreroperations.h"
#include "explorersource.h"
#include "projecttarget.h"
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

EditorState frontProject(const QString& conf) {
    EditorState e;
    e.front = ProjectConfTarget::keyFor(conf);
    e.projectConf = conf;
    e.open.insert(e.front, ExplorerEntry::State::Open);
    return e;
}

EditorState untitled() {
    EditorState e;
    e.front = SaveTarget::key(UntitledTarget::kKind, "1");
    return e;
}

}  // namespace

class ProjectSectionTest : public QObject {
    Q_OBJECT
private:
    QTemporaryDir dir_;
    StubTemplateCatalog catalog_;
    Settings settings_;
    std::unique_ptr<TemplateLibrary> library_;
    QString folder_, conf_;

    std::unique_ptr<ProjectSection> section() {
        return std::make_unique<ProjectSection>(*library_, settings_, dir_.filePath("projects.json"), nullptr);
    }

private slots:
    void init() {
        QVERIFY(dir_.isValid());
        library_ = std::make_unique<TemplateLibrary>(catalog_, dir_.filePath("templates"), dir_.filePath("projects.json"));
        folder_ = dir_.filePath("alpha");
        QVERIFY(QDir().mkpath(folder_));
        conf_ = folder_ + "/alpha.conf";
        QFile f(conf_);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[gstpipestudio]\nversion=1\nname=alpha\n");
    }

    void cleanup() { QDir(folder_).removeRecursively(); }

    // The front tab's project is shown; an untitled front tab keeps the last one shown.
    void keepsTheLastProjectWhileTheFrontTabHasNone() {
        auto s = section();
        s->editorChanged(frontProject(conf_));
        QCOMPARE(s->location(frontProject(conf_)), folder_);
        s->editorChanged(untitled());
        QCOMPARE(s->location(untitled()), folder_);
        QVERIFY(!s->idle(untitled()));
    }

    // A section never told about a project shows none.
    void showsNothingBeforeAnyProject() {
        auto s = section();
        QVERIFY(s->location(untitled()).isEmpty());
        QVERIFY(s->idle(untitled()));
    }

    // The folder went away: kept while a tab still holds one of its files, gone once none does.
    void aDeletedFolderStaysOnlyWhileATabHoldsIt() {
        auto s = section();
        s->editorChanged(frontProject(conf_));
        QVERIFY(QDir(folder_).removeRecursively());

        EditorState held = untitled();
        held.open.insert(ProjectConfTarget::keyFor(conf_), ExplorerEntry::State::Deleted);
        s->editorChanged(held);
        QCOMPARE(s->location(held), folder_);

        s->editorChanged(untitled());
        QVERIFY(s->location(untitled()).isEmpty());
    }

    // The Explorer tells its sections what the window shows: its header follows the section's memory.
    void theExplorerTellsItsSections() {
        StubExplorerOperations ops;
        auto s = section();
        Explorer explorer("Explorer", {s.get()}, ops);
        explorer.present(frontProject(conf_));
        QVERIFY(!explorer.idle());
        explorer.present(untitled());
        QVERIFY(!explorer.idle());
        QVERIFY(QDir(folder_).removeRecursively());
        explorer.refresh();
        QVERIFY(explorer.idle());
    }
};

QTEST_MAIN(ProjectSectionTest)
#include "projectsection_test.moc"
