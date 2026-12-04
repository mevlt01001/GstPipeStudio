#include <QtTest>

#include "appservices.h"
#include "boxplacement.h"
#include "diagnosticlog.h"
#include "graph.h"
#include "imcptool.h"
#include "ipipelineexporter.h"
#include "mcpaudit.h"
#include "mcpclientinstaller.h"
#include "mcpservercore.h"
#include "modulename.h"
#include "pipelinecompiler.h"
#include "pluginscaffolder.h"
#include "pluginspec.h"
#include "plugintoolchain.h"
#include "runtime.h"
#include "wire.h"

#ifdef GPS_HAS_RUNTIME_SDK
#include "gps_runtime/pipeline.hpp"
#endif

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

class ApplicationTest : public QObject {
    Q_OBJECT
private slots:
    void pluginSpecValidationAndJsonRoundTrip() {
        QVERIFY(!PluginSpec::idError("123bad").isEmpty());
        QVERIFY(!PluginSpec::idError("BadUpper").isEmpty());
        QVERIFY(PluginSpec::idError("good_elem1").isEmpty());

        PluginSpec spec;
        spec.id = "custom_overlay";
        spec.longName = "Custom Overlay";
        spec.description = "2-to-1 overlay with mailbox";
        spec.ports = {
            {"sink_video", PluginDirection::Sink, PluginPresence::Always, PluginCaps::VideoRaw, "RGBA"},
            {"sink_param", PluginDirection::Sink, PluginPresence::Always, PluginCaps::CustomMime, "application/x-float",
             PluginInput::Mailbox, "0.5"},
            {"src", PluginDirection::Src, PluginPresence::Always, PluginCaps::VideoRaw, "RGBA"},
        };
        spec.properties.push_back({"alpha", "Alpha", "Overlay alpha", PluginPropertyType::Float, "0.5", "0.0", "1.0",
                                   PluginMutability::Playing, true});
        QCOMPARE(spec.error(), QString());
        QCOMPARE(spec.resolvedArchetype(), PluginArchetype::GeneralElement);

        PluginSpec loaded;
        QString err;
        QVERIFY2(PluginSpec::fromJson(spec.toJson(), &loaded, &err), qPrintable(err));
        QCOMPARE(loaded.id, spec.id);
        QCOMPARE(loaded.ports.size(), 3);
        QCOMPARE(loaded.ports[1].inputMode, PluginInput::Mailbox);
        QCOMPARE(loaded.ports[1].mailboxDefault, QString("0.5"));
        QCOMPARE(loaded.properties.size(), 1);
        QCOMPARE(loaded.properties[0].name, QString("alpha"));
    }

    void pluginScaffolderPreservesUserCodeAndBuildsPrompt() {
        PluginSpec spec;
        spec.id = "my_thresh";
        spec.longName = "My Threshold";
        spec.description = "Thresholds pixels";
        spec.properties.push_back({"threshold", "Threshold", "Cut-off", PluginPropertyType::Int, "128", "0", "255",
                                   PluginMutability::Playing, true});

        QString src = PluginScaffolder::source(spec);
        QVERIFY(src.contains("BEGIN GPS_PLUGIN_SPEC"));
        QVERIFY(src.contains("END GPS_PLUGIN_SPEC"));
        QVERIFY(src.contains("threshold"));

        // Simulate user-authored algorithm outside marker regions.
        const QString userMarker = "// USER_CUSTOM_ALGO_LINE_KEEP_ME";
        src.replace("return GST_FLOW_OK;", userMarker + "\n        return GST_FLOW_OK;");

        // Update spec by adding a second property and verify user code survives.
        spec.properties.push_back({"invert", "Invert", "Invert output", PluginPropertyType::Bool, "false", {}, {},
                                   PluginMutability::Playing, false});
        QString err;
        QVERIFY2(PluginScaffolder::updateSpecRegions(spec, &src, &err), qPrintable(err));
        QVERIFY(src.contains(userMarker));
        QVERIFY(src.contains("invert"));

        const QString prompt = PluginScaffolder::generateAiPrompt(spec, src);
        QVERIFY(prompt.contains("my_thresh"));
        QVERIFY(prompt.contains("GPS_PLUGIN_SPEC"));
    }

    void diagnosticParserParsesCompilerErrors() {
        const QString output =
            "/tmp/my_elem/my_elem.cpp:42:17: error: 'unknown_var' was not declared in this scope\n"
            "/tmp/my_elem/my_elem.cpp:12:5: warning: unused variable 'x' [-Wunused-variable]\n";
        const QList<BuildDiagnostic> diags = DiagnosticParser::parse(output);
        QCOMPARE(diags.size(), 2);
        QCOMPARE(diags[0].line, 42);
        QCOMPARE(diags[0].column, 17);
        QCOMPARE(diags[0].severity, QString("error"));
        QCOMPARE(diags[1].severity, QString("warning"));
    }

    void diagnosticLogIsolatesChannels() {
        DiagnosticLog log;
        QSignalSpy spy(&log, &DiagnosticLog::recorded);
        log.info(LogChannel::PluginBuild, "my_elem", "Building...");
        log.error(LogChannel::Mcp, "gps-mcp", "Invalid tool args");
        QCOMPARE(spy.count(), 2);
        QCOMPARE(log.records(LogChannel::PluginBuild).size(), 1);
        QCOMPARE(log.records(LogChannel::Mcp).size(), 1);
        QCOMPARE(log.records(LogChannel::System).size(), 0);
        QVERIFY(log.records(LogChannel::PluginBuild)[0].formatted().contains("[plugin:my_elem]"));
    }

    void boxPlacementAvoidsOverlapAndMakesRoomForQueue() {
        gps::Graph g;
        const std::string srcName = g.addElement("videotestsrc", {}, 40, 40);
        const std::string sinkName = g.addElement("fakesink", {}, 300, 40);
        QVERIFY(g.linkExisting(srcName, "src", sinkName, "sink"));

        const std::string newName = g.addElement("identity", {}, 40, 40);
        BoxPlacement::placeNew(g, {newName}, [](const std::string&) { return 100.0; });
        QVERIFY(g.find(newName)->y > 40.0);

        const std::string qName = g.insertQueue(srcName, "src");
        QVERIFY(!qName.empty());
        BoxPlacement::makeRoomForQueue(g, srcName, qName);
        QVERIFY(g.find(sinkName)->x > g.find(qName)->x);
    }

    void elementDiagnosticWireRoundTrip() {
        gps::UpdateResult res;
        res.status = "error";
        res.diagnostics.push_back({"conv_0", "sink", "caps mismatch", true});
        const std::string json = gps::toJson(res);
        gps::UpdateResult decoded;
        QVERIFY(gps::fromJson(json, &decoded));
        QCOMPARE(decoded.diagnostics.size(), size_t(1));
        QCOMPARE(QString::fromStdString(decoded.diagnostics[0].element), QString("conv_0"));
        QCOMPARE(QString::fromStdString(decoded.diagnostics[0].pad), QString("sink"));
        QVERIFY(decoded.diagnostics[0].isError);
    }

    void pipelineCompilerProducesDualPersonalitySharedLibrary() {
        QVERIFY(!ModuleName::validate("123bad").isEmpty());
        QVERIFY(!ModuleName::validate("BadUpper").isEmpty());
        QVERIFY(ModuleName::validate("test_export").isEmpty());

#ifndef GPS_HAS_RUNTIME_SDK
        QSKIP("GpsRuntimeSdk::Runtime not linked in this build");
#else
        if (QStandardPaths::findExecutable("cmake").isEmpty()) QSKIP("cmake not available");

        gps::Graph g;
        const std::string src = g.addSource("videotestsrc", {{"num-buffers", "3"}});
        const std::string sink = g.addAfter(src, "src", "fakesink", "sink");
        QVERIFY(!sink.empty());
        g.setExposed({{"frames", src, "num-buffers"}});

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        PipelineExportOptions opts;
        opts.moduleName = "test_export";
        opts.outputDir = tempDir.path();
        opts.version = "0.2.0";
        opts.description = "Unit test exported pipeline";

        ExportToolchain tools{QStandardPaths::findExecutable("cmake"), QStandardPaths::findExecutable("ninja"), {}};
        const PipelineExportResult res = PipelineCompiler::compile(g, opts, tools);
        QVERIFY2(res.ok, qPrintable(res.error + "\n" + res.output));
        QVERIFY(QFileInfo::exists(res.soPath));
        QVERIFY(QFileInfo::exists(res.integrationDocPath));
        QVERIFY(QFileInfo::exists(res.exampleHostPath));
        QVERIFY(QFileInfo::exists(QDir(tempDir.path()).filePath("include/gps_runtime/abi.h")));
        QVERIFY(QFileInfo::exists(QDir(tempDir.path()).filePath("include/gps_runtime/pipeline.hpp")));

        // 1. Load via gps::runtime::Pipeline C++ wrapper
        std::string err;
        auto pipe = gps::runtime::Pipeline::open(res.soPath.toStdString(), &err);
        QVERIFY2(pipe.has_value(), err.c_str());
        QCOMPARE(QString::fromStdString(pipe->manifest().name), QString("test_export"));
        QCOMPARE(QString::fromStdString(pipe->manifest().version), QString("0.2.0"));
        QCOMPARE(pipe->manifest().params.size(), size_t(1));
        QCOMPARE(QString::fromStdString(pipe->manifest().params[0].name), QString("frames"));

        QVERIFY2(pipe->setParam("frames", "2", &err), err.c_str());
        QCOMPARE(QString::fromStdString(pipe->getParam("frames").value_or("")), QString("2"));
        QVERIFY2(pipe->start(&err), err.c_str());
        QVERIFY2(pipe->waitForEos(5000, &err), err.c_str());
        pipe->stop();

        // 2. Verify native GStreamer plugin personality via gst-inspect-1.0
        const QString gstInspect = QStandardPaths::findExecutable("gst-inspect-1.0");
        if (!gstInspect.isEmpty()) {
            QProcess proc;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("GST_PLUGIN_PATH", tempDir.path());
            proc.setProcessEnvironment(env);
            proc.start(gstInspect, {"test_export"});
            QVERIFY(proc.waitForFinished(15000));
            const QString inspectOut = QString::fromUtf8(proc.readAllStandardOutput());
            QVERIFY2(proc.exitCode() == 0, qPrintable(inspectOut + "\n" + QString::fromUtf8(proc.readAllStandardError())));
            QVERIFY(inspectOut.contains("frames"));
        }
#endif
    }

    void mcpClientInstallerJsonAndTomlRoundTrip() {
        QTemporaryDir homeDir;
        QVERIFY(homeDir.isValid());
        const QString home = homeDir.path();
        const McpClientEnv env{home, QStringLiteral(GPS_AGENT_PLUGIN_DIR), QStringLiteral("/usr/bin/gps-mcp"), false, false};
        QVERIFY(QFileInfo::exists(QDir(env.agentPluginDir).filePath("plugin.json")));

        const QString agPath = QDir(home).filePath(".gemini/config/mcp_config.json");
        const QString legacyPath = QDir(home).filePath(".gemini/config/plugins/gstpipestudio/mcp_config.json");
        QVERIFY(QDir().mkpath(QFileInfo(legacyPath).absolutePath()));
        {
            QFile f(legacyPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"({"mcpServers":{"gstpipestudio":{"command":"old-bin"},"other-plugin":{"command":"other-plugin-bin"}}})");
        }
        {
            QFile f(agPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"({"extra":42,"mcpServers":{"other":{"command":"other-bin"}}})");
        }
        QVERIFY(!McpClientInstaller::status(McpClient::Antigravity, env).installed);
        QString err;
        QVERIFY2(McpClientInstaller::install(McpClient::Antigravity, env, "/usr/bin/gps-mcp", &err), qPrintable(err));
        const McpClientStatus agStatus = McpClientInstaller::status(McpClient::Antigravity, env);
        QVERIFY(agStatus.detected);
        QVERIFY(agStatus.installed);
        QCOMPARE(agStatus.configPath, agPath);
        {
            QFile f(agPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
            QCOMPARE(root.value("extra").toInt(), 42);
            const QJsonObject servers = root.value("mcpServers").toObject();
            QCOMPARE(servers.value("other").toObject().value("command").toString(), QString("other-bin"));
            QCOMPARE(servers.value("gstpipestudio").toObject().value("command").toString(), QString("/usr/bin/gps-mcp"));
        }
        {
            QFile f(legacyPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QJsonObject servers = QJsonDocument::fromJson(f.readAll()).object().value("mcpServers").toObject();
            QVERIFY(!servers.contains("gstpipestudio"));
            QVERIFY(servers.contains("other-plugin"));
        }
        QVERIFY2(McpClientInstaller::uninstall(McpClient::Antigravity, env, &err), qPrintable(err));
        QVERIFY(!McpClientInstaller::status(McpClient::Antigravity, env).installed);
        {
            QFile f(agPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
            QCOMPARE(root.value("mcpServers").toObject().value("other").toObject().value("command").toString(),
                     QString("other-bin"));
        }

        // 2. Claude Code: installs ~/.claude.json + ~/.claude/skills/gstpipestudio-*
        QVERIFY2(McpClientInstaller::install(McpClient::ClaudeCode, env, "/usr/bin/gps-mcp", &err), qPrintable(err));
        QVERIFY(McpClientInstaller::status(McpClient::ClaudeCode, env).installed);
        QVERIFY(QFileInfo::exists(QDir(home).filePath(".claude/skills/gstpipestudio-pipeline-architect/SKILL.md")));
        QVERIFY(QFileInfo::exists(QDir(home).filePath(".claude/skills/gstpipestudio-custom-element-sdk/SKILL.md")));
        QVERIFY(QFileInfo::exists(QDir(home).filePath(".claude/skills/gstpipestudio-runtime-so-handoff/SKILL.md")));
        QVERIFY2(McpClientInstaller::uninstall(McpClient::ClaudeCode, env, &err), qPrintable(err));
        QVERIFY(!McpClientInstaller::status(McpClient::ClaudeCode, env).installed);
        QVERIFY(!QFileInfo::exists(QDir(home).filePath(".claude/skills/gstpipestudio-pipeline-architect")));

        // 3. Malformed JSON is never clobbered (Claude Desktop)
        const QString claudePath = QDir(home).filePath(".config/Claude/claude_desktop_config.json");
        QVERIFY(QDir().mkpath(QFileInfo(claudePath).absolutePath()));
        {
            QFile f(claudePath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("{broken json");
        }
        QVERIFY(!McpClientInstaller::install(McpClient::ClaudeDesktop, env, "/usr/bin/gps-mcp", &err));
        QVERIFY(!err.isEmpty());
        {
            QFile f(claudePath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(f.readAll()), QString("{broken json"));
        }

        // 4. TOML merge preserves comments/tables & installs Codex skills (Codex)
        const QString codexPath = QDir(home).filePath(".codex/config.toml");
        QVERIFY(QDir().mkpath(QFileInfo(codexPath).absolutePath()));
        {
            QFile f(codexPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("# User Codex config\nmodel = \"gpt-5\"\n\n[mcp_servers.existing]\ncommand = \"foo\"\n\n"
                    "[plugins.\"gstpipestudio@gstpipestudio-local\"]\nenabled = true\n");
        }
        QVERIFY2(McpClientInstaller::install(McpClient::Codex, env, "/usr/bin/gps-mcp", &err), qPrintable(err));
        QVERIFY(McpClientInstaller::status(McpClient::Codex, env).installed);
        QVERIFY(QFileInfo::exists(QDir(home).filePath(".agents/skills/gstpipestudio-pipeline-architect/SKILL.md")));
        QVERIFY2(McpClientInstaller::install(McpClient::Codex, env, "/usr/bin/gps-mcp", &err), qPrintable(err));
        {
            QFile f(codexPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY(text.contains("# User Codex config"));
            QVERIFY(text.contains("[mcp_servers.existing]"));
            QCOMPARE(text.count("[mcp_servers.gstpipestudio]"), 1);
            QVERIFY(text.contains("[plugins.\"gstpipestudio@gstpipestudio-local\"]"));
            QVERIFY(text.contains("command = \"/usr/bin/gps-mcp\""));
        }
        QVERIFY2(McpClientInstaller::uninstall(McpClient::Codex, env, &err), qPrintable(err));
        QVERIFY(!McpClientInstaller::status(McpClient::Codex, env).installed);
        QVERIFY(!QFileInfo::exists(QDir(home).filePath(".agents/skills/gstpipestudio-pipeline-architect")));
        {
            QFile f(codexPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY(text.contains("# User Codex config"));
            QVERIFY(text.contains("[mcp_servers.existing]"));
            QVERIFY(!text.contains("[mcp_servers.gstpipestudio]"));
            QVERIFY(!text.contains("[marketplaces.gstpipestudio-local]"));
            QVERIFY(text.contains("[plugins.\"gstpipestudio@gstpipestudio-local\"]"));
        }
    }

    void mcpAuditLoggerFastTailSequenceAndClear() {
        QTemporaryDir auditDir;
        QVERIFY(auditDir.isValid());
        {
            McpAuditLogger logger(auditDir.path());
            for (int i = 1; i <= 15; ++i) {
                McpAuditEntry e;
                e.clientName = "test";
                e.method = "tools/call";
                e.toolOrResource = QString("tool_%1").arg(i);
                QCOMPARE(logger.record(e), qint64(i));
            }
        }
        McpAuditLogger reopened(auditDir.path());
        McpAuditEntry next;
        next.clientName = "test";
        next.method = "tools/call";
        next.toolOrResource = "tool_16";
        QCOMPARE(reopened.record(next), qint64(16));

        reopened.clear();
        QCOMPARE(reopened.record(next), qint64(1));
    }

    void mcpServerCoreRegistersAndExecutesCustomTool() {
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
            QJsonObject execute(McpToolContext& /*ctx*/, const QJsonObject& args, bool* isError) const override {
                if (isError) *isError = false;
                return QJsonObject{
                    {"content", QJsonArray{QJsonObject{{"type", "text"},
                                                       {"text", QString("echo:%1").arg(args.value("msg").toString())}}}},
                    {"isError", false},
                };
            }
        };

        QTemporaryDir auditDir;
        QVERIFY(auditDir.isValid());
        StudioConfig cfg;
        cfg.paths = AppPaths::under(auditDir.path(), auditDir.path());
        Settings settings;
        AppServices services(cfg, settings);
        McpAuditLogger audit(auditDir.path());
        McpServerCore server(services.agents(), audit, /*headless=*/true);

        QVERIFY(server.registerTool(std::make_unique<CustomEchoTool>()));
        QVERIFY(!server.registerTool(std::make_unique<CustomEchoTool>()));

        const auto listResp = server.handleMessage(
            QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/list"}, {"params", QJsonObject{}}});
        QVERIFY(listResp.has_value());
        const QJsonArray tools = listResp->value("result").toObject().value("tools").toArray();
        bool found = false;
        for (const auto& t : tools) {
            if (t.toObject().value("name").toString() == "custom_echo") {
                found = true;
                break;
            }
        }
        QVERIFY(found);

        const auto callResp = server.handleMessage(QJsonObject{
            {"jsonrpc", "2.0"},
            {"id", 2},
            {"method", "tools/call"},
            {"params", QJsonObject{{"name", "custom_echo"}, {"arguments", QJsonObject{{"msg", "hello_modular"}}}}},
        });
        QVERIFY(callResp.has_value());
        const QJsonObject result = callResp->value("result").toObject();
        QVERIFY(!result.value("isError").toBool(true));
        QCOMPARE(result.value("content").toArray().at(0).toObject().value("text").toString(),
                 QString("echo:hello_modular"));
    }

    void sharedLibPipelineExporterInterface() {
        SharedLibPipelineExporter concrete;
        IPipelineExporter* exporter = &concrete;

        QCOMPARE(exporter->exporterId(), QString("shared_lib"));
        QVERIFY(!exporter->validateName("123bad").isEmpty());
        QVERIFY(exporter->validateName("valid_mod").isEmpty());

        gps::Graph g;
        PipelineExportOptions opts;
        opts.moduleName = "123bad";
        opts.outputDir = QDir::tempPath();
        const PipelineExportResult res = exporter->exportGraph(g, opts);
        QVERIFY(!res.ok);
        QVERIFY(!res.error.isEmpty());
    }
};

QTEST_MAIN(ApplicationTest)
#include "application_test.moc"
