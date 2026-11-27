// mcpclientinstaller.cpp – see mcpclientinstaller.h.
#include "mcpclientinstaller.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace {

constexpr const char* kServerKey = "gstpipestudio";
constexpr const char* kCodexSectionHeader = "[mcp_servers.gstpipestudio]";
constexpr const char* kCodexMarketplaceHeader = "[marketplaces.gstpipestudio-local]";
constexpr const char* kCodexPluginHeader = "[plugins.\"gstpipestudio@gstpipestudio-local\"]";
constexpr const char* kSkillPrefix = "gstpipestudio-";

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

QString antigravityPluginDir(const QString& home) {
    return QDir(home).filePath(".gemini/config/plugins/gstpipestudio");
}

QString antigravityLegacyMcpPath(const QString& home) {
    return QDir(home).filePath(".gemini/config/mcp_config.json");
}

QString configPathFor(McpClient client, const QString& home) {
    const QDir h(home);
    switch (client) {
    case McpClient::Antigravity: return QDir(antigravityPluginDir(home)).filePath("mcp_config.json");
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

bool copyFileOverwrite(const QString& src, const QString& dst, QString* error) {
    if (!QDir().mkpath(QFileInfo(dst).absolutePath())) {
        if (error) *error = QString("Cannot create directory for %1").arg(dst);
        return false;
    }
    if (QFileInfo::exists(dst) && !QFile::remove(dst)) {
        if (error) *error = QString("Cannot overwrite %1").arg(dst);
        return false;
    }
    if (!QFile::copy(src, dst)) {
        if (error) *error = QString("Cannot copy %1 to %2").arg(src, dst);
        return false;
    }
    return true;
}

bool copyDirRecursive(const QString& srcDir, const QString& dstDir, const QStringList& skipTopEntries, QString* error) {
    QDir src(srcDir);
    if (!src.exists()) {
        if (error) *error = QString("Missing source directory: %1").arg(srcDir);
        return false;
    }
    if (!QDir().mkpath(dstDir)) {
        if (error) *error = QString("Cannot create directory: %1").arg(dstDir);
        return false;
    }
    const QFileInfoList entries = src.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden);
    for (const QFileInfo& info : entries) {
        if (skipTopEntries.contains(info.fileName())) continue;
        const QString target = QDir(dstDir).filePath(info.fileName());
        if (info.isDir()) {
            if (!copyDirRecursive(info.absoluteFilePath(), target, {}, error)) return false;
        } else {
            if (!copyFileOverwrite(info.absoluteFilePath(), target, error)) return false;
        }
    }
    return true;
}

void installBundledSkillsTo(const QString& skillsDestRoot) {
    const QString pluginDir = McpClientInstaller::findAgentPluginDir();
    if (pluginDir.isEmpty()) return;
    const QDir skillsSrc(QDir(pluginDir).filePath("skills"));
    if (!skillsSrc.exists()) return;

    const QFileInfoList skillDirs = skillsSrc.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& sd : skillDirs) {
        if (!QFileInfo::exists(QDir(sd.absoluteFilePath()).filePath("SKILL.md"))) continue;
        const QString dest = QDir(skillsDestRoot).filePath(QString::fromLatin1(kSkillPrefix) + sd.fileName());
        copyDirRecursive(sd.absoluteFilePath(), dest, {}, nullptr);
    }
}

void uninstallBundledSkillsFrom(const QString& skillsDestRoot) {
    QDir root(skillsDestRoot);
    if (!root.exists()) return;
    const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& d : dirs) {
        if (d.fileName().startsWith(QLatin1String(kSkillPrefix))) {
            QDir(d.absoluteFilePath()).removeRecursively();
        }
    }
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

// Finds [startLine, endLine) of a given TOML table header in a line list.
std::pair<int, int> findTomlSection(const QStringList& lines, const QString& header) {
    int start = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines[i].trimmed() == header) {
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

void upsertTomlSection(QStringList& lines, const QString& header, const QStringList& bodyLines) {
    QStringList sectionLines{header};
    sectionLines.append(bodyLines);
    const auto [start, end] = findTomlSection(lines, header);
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
}

void removeTomlSection(QStringList& lines, const QString& header) {
    const auto [start, end] = findTomlSection(lines, header);
    if (start < 0) return;
    QStringList updated;
    for (int i = 0; i < start; ++i) updated.append(lines[i]);
    for (int i = end; i < lines.size(); ++i) updated.append(lines[i]);
    while (!updated.isEmpty() && updated.last().trimmed().isEmpty()) updated.removeLast();
    lines = std::move(updated);
}

bool isTomlInstalled(const QString& path) {
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    const QString text = QString::fromUtf8(file.readAll());
    const QStringList lines = text.split('\n');
    const auto [start, end] = findTomlSection(lines, QString::fromLatin1(kCodexSectionHeader));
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

bool installAntigravityPlugin(const QString& home, const QString& command, QString* error) {
    // Migrate out any legacy global gstpipestudio entry to avoid duplicate-server collisions.
    if (!uninstallJson(antigravityLegacyMcpPath(home), error)) return false;

    const QString dstDir = antigravityPluginDir(home);
    const QString srcDir = McpClientInstaller::findAgentPluginDir();
    if (!srcDir.isEmpty()) {
        if (!copyDirRecursive(srcDir, dstDir, {".claude-plugin", ".mcp.json"}, error)) return false;
    } else {
        const QJsonObject fallbackManifest{
            {"name", "gstpipestudio"},
            {"displayName", "GstPipeStudio"},
            {"description", "Audited GStreamer/DeepStream pipeline IDE, ElementSDK, and RuntimeSDK MCP driver."},
            {"version", "0.5.0"},
        };
        if (!writeAtomicUtf8(QDir(dstDir).filePath("plugin.json"),
                             QJsonDocument(fallbackManifest).toJson(QJsonDocument::Indented), error)) {
            return false;
        }
    }

    return installJson(QDir(dstDir).filePath("mcp_config.json"), command, error);
}

bool uninstallAntigravityPlugin(const QString& home, QString* error) {
    if (!uninstallJson(antigravityLegacyMcpPath(home), error)) return false;
    QDir pluginDir(antigravityPluginDir(home));
    if (pluginDir.exists() && !pluginDir.removeRecursively()) {
        if (error) *error = QString("Cannot remove plugin directory %1").arg(pluginDir.absolutePath());
        return false;
    }
    return true;
}

bool installCodexPluginFiles(const QString& home, const QString& command, QString* marketplaceDirOut) {
    const QString srcDir = McpClientInstaller::findAgentPluginDir();
    if (srcDir.isEmpty()) return false;

    const QString marketplaceDir = QDir(home).filePath(".codex/marketplaces/gstpipestudio");
    const QString marketplacePluginDir = QDir(marketplaceDir).filePath("plugins/gstpipestudio");
    const QString cachePluginDir = QDir(home).filePath(".codex/plugins/cache/gstpipestudio-local/gstpipestudio/0.5.0");

    for (const QString& dest : {marketplacePluginDir, cachePluginDir}) {
        if (!copyDirRecursive(srcDir, dest, {}, nullptr)) return false;
        installJson(QDir(dest).filePath(".mcp.json"), command, nullptr);
    }

    const QJsonObject marketplace{
        {"name", "gstpipestudio-local"},
        {"interface", QJsonObject{{"displayName", "GstPipeStudio"}}},
        {"plugins",
         QJsonArray{QJsonObject{
             {"name", "gstpipestudio"},
             {"source", QJsonObject{{"source", "local"}, {"path", "./plugins/gstpipestudio"}}},
             {"policy", QJsonObject{{"installation", "AVAILABLE"}, {"authentication", "ON_INSTALL"}}},
             {"category", "Engineering"},
         }}},
    };
    if (!writeAtomicUtf8(QDir(marketplaceDir).filePath(".agents/plugins/marketplace.json"),
                         QJsonDocument(marketplace).toJson(QJsonDocument::Indented), nullptr)) {
        return false;
    }
    if (marketplaceDirOut) *marketplaceDirOut = marketplaceDir;
    return true;
}

bool installToml(const QString& path, const QString& command, const QString& home, QString* error) {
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

    upsertTomlSection(lines, QString::fromLatin1(kCodexSectionHeader),
                      {QString("command = \"%1\"").arg(escapeTomlBasicString(command))});

    QString marketplaceDir;
    if (installCodexPluginFiles(home, command, &marketplaceDir)) {
        upsertTomlSection(lines, QString::fromLatin1(kCodexMarketplaceHeader),
                          {QStringLiteral("source_type = \"local\""),
                           QString("source = \"%1\"").arg(escapeTomlBasicString(marketplaceDir))});
        upsertTomlSection(lines, QString::fromLatin1(kCodexPluginHeader), {QStringLiteral("enabled = true")});
    }

    const QByteArray out = (lines.join('\n') + '\n').toUtf8();
    return writeAtomicUtf8(path, out, error);
}

bool uninstallToml(const QString& path, const QString& home, QString* error) {
    QDir(QDir(home).filePath(".codex/marketplaces/gstpipestudio")).removeRecursively();
    QDir(QDir(home).filePath(".codex/plugins/cache/gstpipestudio-local")).removeRecursively();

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

    removeTomlSection(lines, QString::fromLatin1(kCodexSectionHeader));
    removeTomlSection(lines, QString::fromLatin1(kCodexMarketplaceHeader));
    removeTomlSection(lines, QString::fromLatin1(kCodexPluginHeader));

    const QByteArray out = lines.isEmpty() ? QByteArray() : (lines.join('\n') + '\n').toUtf8();
    return writeAtomicUtf8(path, out, error);
}

}  // namespace

QString McpClientInstaller::findAgentPluginDir() {
    auto valid = [](const QString& path) {
        return !path.isEmpty() && QFileInfo::exists(QDir(path).filePath("plugin.json"));
    };
    const QString env = qEnvironmentVariable("GPS_AGENT_PLUGIN_DIR");
    if (valid(env)) return QDir(env).absolutePath();
    if (QCoreApplication::instance()) {
        const QString installed =
            QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../agent_plugin/gstpipestudio");
        if (valid(installed)) return installed;
    }
#ifdef GPS_AGENT_PLUGIN_DIR
    const QString compiled = QStringLiteral(GPS_AGENT_PLUGIN_DIR);
    if (valid(compiled)) return QDir(compiled).absolutePath();
#endif
    return {};
}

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
    if (client == McpClient::Antigravity) {
        s.installed = isJsonInstalled(s.configPath) || isJsonInstalled(antigravityLegacyMcpPath(home));
    } else {
        s.installed = m.isToml ? isTomlInstalled(s.configPath) : isJsonInstalled(s.configPath);
    }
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
    const QString home = resolveHome(homeOverride);
    if (client == McpClient::Antigravity) {
        return installAntigravityPlugin(home, cmd, error);
    }
    const QString path = configPathFor(client, home);
    const bool ok = metaFor(client).isToml ? installToml(path, cmd, home, error) : installJson(path, cmd, error);
    if (ok && client == McpClient::ClaudeCode) {
        installBundledSkillsTo(QDir(home).filePath(".claude/skills"));
    } else if (ok && client == McpClient::Codex) {
        installBundledSkillsTo(QDir(home).filePath(".agents/skills"));
    }
    return ok;
}

bool McpClientInstaller::uninstall(McpClient client, const QString& homeOverride, QString* error) {
    const QString home = resolveHome(homeOverride);
    if (client == McpClient::Antigravity) {
        return uninstallAntigravityPlugin(home, error);
    }
    const QString path = configPathFor(client, home);
    const bool ok = metaFor(client).isToml ? uninstallToml(path, home, error) : uninstallJson(path, error);
    if (ok && client == McpClient::ClaudeCode) {
        uninstallBundledSkillsFrom(QDir(home).filePath(".claude/skills"));
    } else if (ok && client == McpClient::Codex) {
        uninstallBundledSkillsFrom(QDir(home).filePath(".agents/skills"));
    }
    return ok;
}
