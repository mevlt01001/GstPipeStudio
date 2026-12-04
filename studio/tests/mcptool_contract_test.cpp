// mcptool_contract_test.cpp – runs the IMcpTool contract against all 13 built-in tools + CustomEchoTool.
#include <QTemporaryDir>
#include <QtTest>

#include "appservices.h"
#include "builtin_tools.h"
#include "extension_registry.h"
#include "mcptoolcontract.h"

namespace {

class CustomEchoTool final : public IMcpTool {
public:
    QString name() const override { return QStringLiteral("custom_echo"); }
    QString description() const override { return QStringLiteral("Echoes a message."); }
    QJsonObject inputSchema() const override {
        return QJsonObject{
            {"type", "object"},
            {"properties", QJsonObject{{"msg", QJsonObject{{"type", "string"}}}}},
            {"required", QJsonArray{"msg"}},
        };
    }
    QJsonObject execute(McpToolContext&, const QJsonObject& args, bool* isError) const override {
        const QString msg = args.value("msg").toString();
        if (msg.isEmpty()) {
            if (isError) *isError = true;
            return QJsonObject{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", "missing msg"}}}},
                               {"isError", true}};
        }
        if (isError) *isError = false;
        return QJsonObject{
            {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", QString("echo:%1").arg(msg)}}}},
            {"isError", false},
        };
    }
};

}  // namespace

class McpToolContractTest : public QObject {
    Q_OBJECT
private slots:
    void testAllTools() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StudioConfig cfg;
        cfg.paths = AppPaths::under(dir.path(), dir.path());
        cfg.helpers.binDir = qEnvironmentVariable("GPS_BIN_DIR");
        Settings settings;
        AppServices services(cfg, settings);
        AgentServices agentServices = services.agents();

        gps::core::ExtensionRegistry<IMcpTool> registry;
        registerBuiltinMcpTools(registry, QStringLiteral("# Manual"));
        QVERIFY(registry.registerItem("custom_echo", std::make_unique<CustomEchoTool>()));

        std::vector<const IMcpTool*> tools;
        for (const auto& item : registry.items()) {
            tools.push_back(item.get());
        }
        QCOMPARE(tools.size(), size_t(14));

        contract::runMcpToolCollectionContract(tools, [&] {
            return McpToolContext{agentServices.tools, nullptr, this};
        });
    }
};

QTEST_MAIN(McpToolContractTest)
#include "mcptool_contract_test.moc"
