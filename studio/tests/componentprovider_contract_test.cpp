// componentprovider_contract_test.cpp – runs the ComponentProvider contract against TemplateLibrary and PluginLibrary.
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "componentprovidercontract.h"
#include "pluginlibrary.h"
#include "templatelibrary.h"

namespace {

class StubTemplateCatalog final : public ITemplateCatalog {
public:
    bool loaded() const override { return true; }
    QStringList missing(const gps::Graph&) const override { return {}; }
    bool installed(const QString& factory) const override { return factory == "videotestsrc" || factory == "fakesink"; }
    const gps::FactoryDefinition* definition(const QString&) const override { return nullptr; }
    void describe(const QStringList&) override {}
};

class StubPluginRegistry final : public IPluginRegistry {
public:
    explicit StubPluginRegistry(QString id) : id_(std::move(id)) {
        entry_.factory = id_.toStdString();
        entry_.klass = "Filter/Effect/Video";
        entry_.longName = "Contract Plugin";
    }
    bool loaded() const override { return true; }
    void setAvailable(bool on) { available_ = on; }
    const gps::FactoryEntry* entry(const QString& factory) const override {
        return available_ && factory == id_ ? &entry_ : nullptr;
    }
    void forgetFactory(const QString&) override {}
    void reloadList() override {}
    void reloadFactory(const QString&, std::function<void(bool)> done) override {
        if (done) done(true);
    }

private:
    QString id_;
    gps::FactoryEntry entry_;
    bool available_ = false;
};

class StubPluginBuilder final : public IPluginBuilder {
public:
    void build(const PluginBuildRequest&, QObject*, Output, Done done) override {
        if (done) done({});
    }
};

}  // namespace

class ComponentProviderContractTest : public QObject {
    Q_OBJECT
private slots:
    void testProviders_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("TemplateLibrary") << QString("template");
        QTest::newRow("PluginLibrary") << QString("plugin");
    }

    void testProviders() {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        StubTemplateCatalog tmplCatalog;
        StubPluginRegistry pluginReg("contract_plugin");
        StubPluginBuilder pluginBuilder;

        contract::ComponentProviderCase c;
        c.name = kind;
        if (kind == "template") {
            c.existingId = "SampleTemplate";
            c.renameTarget = "RenamedTemplate";
            c.make = [&] {
                auto lib = std::make_unique<TemplateLibrary>(tmplCatalog, dir.filePath("templates"),
                                                             dir.filePath("projects.json"));
                gps::Graph g;
                const std::string src = g.addSource("videotestsrc");
                g.addAfter(src, "src", "fakesink", "sink");
                const SaveResult res = lib->save("SampleTemplate", g);
                if (!res.ok) qWarning() << res.error;
                return lib;
            };
        } else {
            c.existingId = "contract_plugin";
            c.renameTarget = "Contract Plugin Renamed";
            c.expectNullDocumentTarget = true;
            c.expectRenameNoSignal = true;
            c.make = [&] {
                auto lib = std::make_unique<PluginLibrary>(pluginReg, pluginBuilder, HelperPaths{},
                                                           dir.filePath("plugins"));
                PluginSpec spec;
                spec.id = "contract_plugin";
                spec.longName = "Contract Plugin";
                spec.description = "Contract test plugin";
                spec.ports = {
                    {"sink", PluginDirection::Sink, PluginPresence::Always, PluginCaps::VideoRaw, "RGBA"},
                    {"src", PluginDirection::Src, PluginPresence::Always, PluginCaps::VideoRaw, "RGBA"},
                };
                QString err;
                if (!lib->createPlugin(spec, &err)) qWarning() << err;
                pluginReg.setAvailable(true);
                const QString binDir = dir.filePath("plugins/.bin");
                QDir().mkpath(binDir);
                QFile mod(binDir + "/" + lib->moduleFileName("contract_plugin"));
                if (mod.open(QIODevice::WriteOnly)) mod.write("stub");
                lib->reload();
                return lib;
            };
        }
        contract::runComponentProviderContract(c);
    }
};

QTEST_MAIN(ComponentProviderContractTest)
#include "componentprovider_contract_test.moc"
