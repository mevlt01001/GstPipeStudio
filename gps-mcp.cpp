// gps-mcp.cpp – standalone audited MCP JSON-RPC 2.0 stdio server and AI client installer for GstPipeStudio.
#include <QCoreApplication>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMetaObject>
#include <atomic>
#include <iostream>
#include <string>
#include <thread>

#include "appservices.h"
#include "buildinfo.h"
#include "mcpclientinstaller.h"
#include "mcpservercore.h"
#include "processenv.h"

namespace {

void printUsage() {
    std::cout << "Usage: gps-mcp [OPTIONS]\n\n"
              << "MCP Server Options:\n"
              << "  --headless                 Run without forwarding to a live GUI instance\n"
              << "  --audit-dir <dir>          Override MCP audit log & live.sock directory\n\n"
              << "AI Client Registration Options:\n"
              << "  --client-status            Print JSON status for Antigravity, Claude Desktop, Claude Code, Codex\n"
              << "  --install-client <id|all>  Register gps-mcp in client config (antigravity|claude-desktop|claude-code|codex|all)\n"
              << "  --uninstall-client <id|all> Remove gps-mcp from client config\n"
              << "  --home <dir>               Override $HOME for client config paths\n"
              << "  --command <cmd>            Override command written to client config (default: this gps-mcp executable)\n"
              << "  -h, --help                 Show this help message\n";
}

int runClientStatus(const McpClientEnv& env) {
    QJsonArray clients;
    for (const auto& s : McpClientInstaller::detectAll(env)) {
        clients.append(QJsonObject{
            {"id", s.id},
            {"displayName", s.displayName},
            {"configPath", s.configPath},
            {"detected", s.detected},
            {"installed", s.installed},
        });
    }
    std::cout << QJsonDocument(QJsonObject{{"clients", clients}}).toJson(QJsonDocument::Indented).toStdString();
    return 0;
}

int runInstallClient(const QString& target, const QString& command, const McpClientEnv& env) {
    QJsonArray installed;
    QJsonArray skipped;
    if (target.trimmed().toLower() == "all") {
        for (const auto& s : McpClientInstaller::detectAll(env)) {
            if (!s.detected && !s.installed) {
                skipped.append(s.id);
                continue;
            }
            QString err;
            if (!McpClientInstaller::install(s.client, env, command, &err)) {
                std::cerr << "Failed to register " << s.id.toStdString() << ": " << err.toStdString() << '\n';
                return 1;
            }
            installed.append(s.id);
        }
    } else {
        const auto client = McpClientInstaller::parseClientId(target);
        if (!client) {
            std::cerr << "Unknown MCP client '" << target.toStdString()
                      << "'. Valid values: antigravity, claude-desktop, claude-code, codex, all\n";
            return 2;
        }
        QString err;
        if (!McpClientInstaller::install(*client, env, command, &err)) {
            std::cerr << "Failed to register " << target.toStdString() << ": " << err.toStdString() << '\n';
            return 1;
        }
        installed.append(target.trimmed().toLower());
    }
    const QJsonObject out{{"ok", true}, {"installed", installed}, {"skipped", skipped}};
    std::cout << QJsonDocument(out).toJson(QJsonDocument::Indented).toStdString();
    return 0;
}

int runUninstallClient(const QString& target, const McpClientEnv& env) {
    QJsonArray removed;
    if (target.trimmed().toLower() == "all") {
        for (const auto& s : McpClientInstaller::detectAll(env)) {
            if (!s.installed) continue;
            QString err;
            if (!McpClientInstaller::uninstall(s.client, env, &err)) {
                std::cerr << "Failed to uninstall " << s.id.toStdString() << ": " << err.toStdString() << '\n';
                return 1;
            }
            removed.append(s.id);
        }
    } else {
        const auto client = McpClientInstaller::parseClientId(target);
        if (!client) {
            std::cerr << "Unknown MCP client '" << target.toStdString()
                      << "'. Valid values: antigravity, claude-desktop, claude-code, codex, all\n";
            return 2;
        }
        QString err;
        if (!McpClientInstaller::uninstall(*client, env, &err)) {
            std::cerr << "Failed to uninstall " << target.toStdString() << ": " << err.toStdString() << '\n';
            return 1;
        }
        removed.append(target.trimmed().toLower());
    }
    const QJsonObject out{{"ok", true}, {"removed", removed}};
    std::cout << QJsonDocument(out).toJson(QJsonDocument::Indented).toStdString();
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    bool headless = false;
    bool showHelp = false;
    bool clientStatus = false;
    QString installClientTarget;
    QString uninstallClientTarget;
    QString homeOverride;
    QString commandOverride = QStringLiteral("gps-mcp");
    QString auditDir;

    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "--help" || arg == "-h") {
            showHelp = true;
        } else if (arg == "--headless") {
            headless = true;
        } else if (arg == "--client-status") {
            clientStatus = true;
        } else if (arg == "--install-client" && i + 1 < argc) {
            installClientTarget = QString::fromLocal8Bit(argv[++i]);
        } else if (arg.startsWith("--install-client=")) {
            installClientTarget = arg.mid(QString("--install-client=").size());
        } else if (arg == "--uninstall-client" && i + 1 < argc) {
            uninstallClientTarget = QString::fromLocal8Bit(argv[++i]);
        } else if (arg.startsWith("--uninstall-client=")) {
            uninstallClientTarget = arg.mid(QString("--uninstall-client=").size());
        } else if (arg == "--home" && i + 1 < argc) {
            homeOverride = QString::fromLocal8Bit(argv[++i]);
        } else if (arg.startsWith("--home=")) {
            homeOverride = arg.mid(QString("--home=").size());
        } else if (arg == "--command" && i + 1 < argc) {
            commandOverride = QString::fromLocal8Bit(argv[++i]);
        } else if (arg.startsWith("--command=")) {
            commandOverride = arg.mid(QString("--command=").size());
        } else if (arg == "--audit-dir" && i + 1 < argc) {
            auditDir = QString::fromLocal8Bit(argv[++i]);
        } else if (arg.startsWith("--audit-dir=")) {
            auditDir = arg.mid(QString("--audit-dir=").size());
        }
    }

    if (showHelp) {
        printUsage();
        return 0;
    }
    if (clientStatus || !installClientTarget.isEmpty() || !uninstallClientTarget.isEmpty()) {
        QCoreApplication app(argc, argv);
        const McpClientEnv clientEnv = gps::readMcpClientEnv(homeOverride, QStringLiteral(GPS_AGENT_PLUGIN_DIR));
        if (clientStatus) return runClientStatus(clientEnv);
        if (!installClientTarget.isEmpty()) return runInstallClient(installClientTarget, commandOverride, clientEnv);
        return runUninstallClient(uninstallClientTarget, clientEnv);
    }

    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
        qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    app.setOrganizationName("GstPipeStudio");
    app.setApplicationName(BuildInfo::settingsName());

    Settings settings = gps::makeDiskSettings();
    AppServices services(gps::readStudioConfig(GPS_ELEMENT_SDK_BUILD_DIR, auditDir), settings);
    McpServerCore core(services.agents(), services.mcpAudit(), headless);

    std::atomic<bool> eofReached{false};
    std::thread reader([&app, &core, &eofReached] {
        std::string line;
        while (std::getline(std::cin, line)) {
            const QByteArray raw = QByteArray::fromStdString(line).trimmed();
            if (raw.isEmpty()) continue;
            QMetaObject::invokeMethod(
                &app,
                [&core, raw] {
                    QJsonParseError err;
                    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
                    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                        const QJsonObject reply{
                            {"jsonrpc", "2.0"},
                            {"id", QJsonValue::Null},
                            {"error", QJsonObject{{"code", -32700}, {"message", "Parse error"}}},
                        };
                        std::cout << QJsonDocument(reply).toJson(QJsonDocument::Compact).toStdString() << '\n';
                        std::cout.flush();
                        return;
                    }
                    if (const auto response = core.handleMessage(doc.object())) {
                        std::cout << QJsonDocument(*response).toJson(QJsonDocument::Compact).toStdString() << '\n';
                        std::cout.flush();
                    }
                },
                Qt::BlockingQueuedConnection);
        }
        eofReached.store(true);
        QMetaObject::invokeMethod(&app, &QCoreApplication::quit, Qt::QueuedConnection);
    });

    const int rc = app.exec();
    if (eofReached.load()) {
        reader.join();
    } else {
        reader.detach();
    }
    return rc;
}
