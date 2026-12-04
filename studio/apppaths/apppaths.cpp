// apppaths.cpp – see apppaths.h.
#include "apppaths.h"

#include <QDir>

AppPaths AppPaths::under(const QString& rootDir, const QString& auditOverride) {
    const QDir root(rootDir);
    AppPaths out;
    out.state = root.filePath("state");
    out.plugins = root.filePath("plugins");
    out.templates = QDir(root.filePath("data")).filePath("templates");
    out.backups = QDir(out.state).filePath("backups");
    out.mcpAudit = auditOverride.isEmpty() ? QDir(out.state).filePath("mcp") : auditOverride;
    out.ensureCreated();
    return out;
}

AppPaths AppPaths::fromBases(const QString& stateBase, const QString& dataBase, const QString& auditOverride) {
    AppPaths out;
    out.state = stateBase;
    out.plugins = QDir(dataBase).filePath("plugins");
    out.templates = QDir(dataBase).filePath("templates");
    out.backups = QDir(out.state).filePath("backups");
    out.mcpAudit = auditOverride.isEmpty() ? QDir(out.state).filePath("mcp") : auditOverride;
    out.ensureCreated();
    return out;
}

void AppPaths::ensureCreated() const {
    if (!state.isEmpty()) QDir().mkpath(state);
    if (!templates.isEmpty()) QDir().mkpath(templates);
    if (!backups.isEmpty()) QDir().mkpath(backups);
}

QString AppPaths::projectsRegistry() const { return QDir(state).filePath("projects"); }
