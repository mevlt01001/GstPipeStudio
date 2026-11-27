// mcpclientinstaller.cpp – see mcpclientinstaller.h.
#include "mcpclientinstaller.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace {

constexpr const char* kServerKey = "gstpipestudio";
constexpr const char* kCodexSectionHeader = "[mcp_servers.gstpipestudio]";

struct ClientMeta {
    McpClient client;
    const char* id;
    const char* displayName;
    bool isToml;
};

constexpr ClientMeta kClients[] = {
    {McpClient::Antigravity, "antigravity", "Antigravity", false},
    {McpClient::ClaudeDesktop, "claude-desktop", "Claude Desktop", false},
    {McpClient::ClaudeCode, "claude-code", "Claude Code", false},
    {McpClient::Codex, "codex", "Codex", true},
};

const ClientMeta& metaFor(McpClient client) {
    for (const auto& m : kClients) {
        if (m.client == client) return m;
    }
    return kClients[0];
}

QString resolveHome(const QString& homeOverride) {
    return homeOverride.isEmpty() ? QDir::homePath() : QDir(homeOverride).absolutePath();
}

QString configPathFor(McpClient client, const QString& home) {
    const QDir h(home);
    switch (client) {
    case McpClient::Antigravity: return h.filePath(".gemini/config/mcp_config.json");
    case McpClient::ClaudeDesktop: return h.filePath(".config/Claude/claude_desktop_config.json");
    case McpClient::ClaudeCode: return h.filePath(".claude.json");
    case McpClient::Codex: return h.filePath(".codex/config.toml");
    }
    return {};
}

bool isDetected(McpClient client, const QString& home, bool allowPathLookup) {
    const QDir h(home);
    switch (client) {
    case McpClient::Antigravity: return QFileInfo::exists(h.filePath(".gemini"));
    case McpClient::ClaudeDesktop: return QFileInfo::exists(h.filePath(".config/Claude"));
    case McpClient::ClaudeCode:
        return QFileInfo::exists(h.filePath(".claude.json")) || QFileInfo::exists(h.filePath(".claude")) ||
               (allowPathLookup && !QStandardPaths::findExecutable("claude").isEmpty());
    case McpClient::Codex:
        return QFileInfo::exists(h.filePath(".codex")) ||
               (allowPathLookup && !QStandardPaths::findExecutable("codex").isEmpty());
    }
    return false;
}

QString escapeTomlBasicString(QString s) {
    s.replace('\\', "\\\\");
    s.replace('"', "\\\"");
    return s;
}

bool writeAtomicUtf8(const QString& path, const QByteArray& bytes, QString* error) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) *error = QString("Cannot create directory for %1").arg(path);
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = QString("Cannot open %1 for writing: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = QString("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

bool readJsonRoot(const QString& path, QJsonObject* rootOut, bool* existedOut, QString* error) {
    QFile file(path);
    if (!file.exists()) {
        if (existedOut) *existedOut = false;
        *rootOut = QJsonObject{};
        return true;
    }
    if (existedOut) *existedOut = true;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = QString("Cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray raw = file.readAll();
    if (raw.trimmed().isEmpty()) {
        *rootOut = QJsonObject{};
        return true;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QString("Invalid JSON in %1: %2")
                         .arg(path, parseErr.error != QJsonParseError::NoError ? parseErr.errorString()
                                                                              : QStringLiteral("root must be a JSON object"));
        }
        return false;
    }
    *rootOut = doc.object();
    return true;
}

bool isJsonInstalled(const QString& path) {
    QJsonObject root;
    bool existed = false;
    if (!readJsonRoot(path, &root, &existed, nullptr) || !existed) return false;
    const QJsonObject servers = root.value("mcpServers").toObject();
    const QJsonObject entry = servers.value(kServerKey).toObject();
    return !entry.value("command").toString().trimmed().isEmpty();
}

// Finds [startLine, endLine) of [mcp_servers.gstpipestudio] in a TOML line list.
std::pair<int, int> findCodexSection(const QStringList& lines) {
    int start = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines[i].trimmed() == kCodexSectionHeader) {
            start = i;
            break;
        }
    }
    if (start < 0) return {-1, -1};
    int end = lines.size();
    for (int i = start + 1; i < lines.size(); ++i) {
        if (lines[i].trimmed().startsWith('[')) {
            end = i;
            break;
        }
    }
    return {start, end};
}

bool isTomlInstalled(const QString& path) {
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    const QString text = QString::fromUtf8(file.readAll());
    const QStringList lines = text.split('\n');
    const auto [start, end] = findCodexSection(lines);
    if (start < 0) return false;
    for (int i = start + 1; i < end; ++i) {
        const QString trimmed = lines[i].trimmed();
        if (trimmed.startsWith('#') || trimmed.isEmpty()) continue;
        if (trimmed.startsWith("command") && trimmed.contains('=')) {
            return true;
        }
    }
    return false;
}

bool installJson(const QString& path, const QString& command, QString* error) {
    QJsonObject root;
    bool existed = false;
    if (!readJsonRoot(path, &root, &existed, error)) return false;

    QJsonObject servers = root.value("mcpServers").toObject();
    QJsonObject entry = servers.value(kServerKey).toObject();
    entry.insert("command", command);
    servers.insert(kServerKey, entry);
    root.insert("mcpServers", servers);

    const QByteArray out = QJsonDocument(root).toJson(QJsonDocument::Indented);
    return writeAtomicUtf8(path, out, error);
}

bool uninstallJson(const QString& path, QString* error) {
    QJsonObject root;
    bool existed = false;
    if (!readJsonRoot(path, &root, &existed, error)) return false;
    if (!existed) return true;

    QJsonObject servers = root.value("mcpServers").toObject();
    if (!servers.contains(kServerKey)) return true;
    servers.remove(kServerKey);
    root.insert("mcpServers", servers);

    const QByteArray out = QJsonDocument(root).toJson(QJsonDocument::Indented);
    return writeAtomicUtf8(path, out, error);
}

bool installToml(const QString& path, const QString& command, QString* error) {
    QStringList lines;
    QFile file(path);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (error) *error = QString("Cannot read %1: %2").arg(path, file.errorString());
            return false;
        }
        QString existing = QString::fromUtf8(file.readAll());
        existing.replace("\r\n", "\n");
        lines = existing.split('\n');
        while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    }

    const QStringList sectionLines{
        QString::fromLatin1(kCodexSectionHeader),
        QString("command = \"%1\"").arg(escapeTomlBasicString(command)),
    };

    const auto [start, end] = findCodexSection(lines);
    if (start >= 0) {
        QStringList updated;
        for (int i = 0; i < start; ++i) updated.append(lines[i]);
        updated.append(sectionLines);
        if (end < lines.size() && !lines[end].trimmed().isEmpty()) updated.append(QString());
        for (int i = end; i < lines.size(); ++i) updated.append(lines[i]);
        lines = std::move(updated);
    } else {
        if (!lines.isEmpty() && !lines.last().trimmed().isEmpty()) lines.append(QString());
        lines.append(sectionLines);
    }

    const QByteArray out = (lines.join('\n') + '\n').toUtf8();
    return writeAtomicUtf8(path, out, error);
}

bool uninstallToml(const QString& path, QString* error) {
    QFile file(path);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) *error = QString("Cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    QString existing = QString::fromUtf8(file.readAll());
    existing.replace("\r\n", "\n");
    QStringList lines = existing.split('\n');
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();

    const auto [start, end] = findCodexSection(lines);
    if (start < 0) return true;

    QStringList updated;
    for (int i = 0; i < start; ++i) updated.append(lines[i]);
    for (int i = end; i < lines.size(); ++i) updated.append(lines[i]);
    while (!updated.isEmpty() && updated.last().trimmed().isEmpty()) updated.removeLast();

    const QByteArray out = updated.isEmpty() ? QByteArray() : (updated.join('\n') + '\n').toUtf8();
    return writeAtomicUtf8(path, out, error);
}

}  // namespace

QList<McpClientStatus> McpClientInstaller::detectAll(const QString& homeOverride) {
    QList<McpClientStatus> out;
    out.reserve(4);
    for (const auto& m : kClients) {
        out.append(status(m.client, homeOverride));
    }
    return out;
}

McpClientStatus McpClientInstaller::status(McpClient client, const QString& homeOverride) {
    const auto& m = metaFor(client);
    const QString home = resolveHome(homeOverride);
    McpClientStatus s;
    s.client = client;
    s.id = QString::fromLatin1(m.id);
    s.displayName = QString::fromLatin1(m.displayName);
    s.configPath = configPathFor(client, home);
    s.isToml = m.isToml;
    s.detected = isDetected(client, home, homeOverride.isEmpty());
    s.installed = m.isToml ? isTomlInstalled(s.configPath) : isJsonInstalled(s.configPath);
    return s;
}

std::optional<McpClient> McpClientInstaller::parseClientId(const QString& id) {
    const QString norm = id.trimmed().toLower();
    for (const auto& m : kClients) {
        if (norm == QLatin1String(m.id)) return m.client;
    }
    return std::nullopt;
}

QString McpClientInstaller::configSnippet(McpClient client, const QString& command) {
    const QString cmd = command.trimmed().isEmpty() ? QStringLiteral("gps-mcp") : command.trimmed();
    if (metaFor(client).isToml) {
        return QString("[mcp_servers.gstpipestudio]\ncommand = \"%1\"\n").arg(escapeTomlBasicString(cmd));
    }
    const QJsonObject root{
        {"mcpServers", QJsonObject{{kServerKey, QJsonObject{{"command", cmd}}}}},
    };
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool McpClientInstaller::install(McpClient client, const QString& command, const QString& homeOverride,
                                   QString* error) {
    const QString cmd = command.trimmed().isEmpty() ? QStringLiteral("gps-mcp") : command.trimmed();
    const QString path = configPathFor(client, resolveHome(homeOverride));
    return metaFor(client).isToml ? installToml(path, cmd, error) : installJson(path, cmd, error);
}

bool McpClientInstaller::uninstall(McpClient client, const QString& homeOverride, QString* error) {
    const QString path = configPathFor(client, resolveHome(homeOverride));
    return metaFor(client).isToml ? uninstallToml(path, error) : uninstallJson(path, error);
}
