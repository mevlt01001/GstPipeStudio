// mcpclientinstaller.h – single-owner detection and safe JSON/TOML registration for external AI MCP clients.
#pragma once

#include <QList>
#include <QString>
#include <optional>

enum class McpClient {
    Antigravity,
    ClaudeDesktop,
    ClaudeCode,
    Codex,
};

struct McpClientStatus {
    McpClient client = McpClient::Antigravity;
    QString id;
    QString displayName;
    QString configPath;
    bool isToml = false;
    bool detected = false;
    bool installed = false;
};

struct McpClientEnv {
    QString home;
    QString agentPluginDir;
    QString defaultCommand;
    bool claudeOnPath = false;
    bool codexOnPath = false;
};

class McpClientInstaller {
public:
    static QList<McpClientStatus> detectAll(const McpClientEnv& env);
    static McpClientStatus status(McpClient client, const McpClientEnv& env);
    static std::optional<McpClient> parseClientId(const QString& id);
    static QString configSnippet(McpClient client, const QString& command = QStringLiteral("gps-mcp"));
    static bool install(McpClient client, const McpClientEnv& env, const QString& command = {},
                        QString* error = nullptr);
    static bool uninstall(McpClient client, const McpClientEnv& env, QString* error = nullptr);
};
