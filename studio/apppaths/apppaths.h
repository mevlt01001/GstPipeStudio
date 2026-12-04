// apppaths.h – the per-user folder layout passed down from the process owner: state, plugins, templates, backups, and
// MCP audit directory.
#pragma once

#include <QString>

struct AppPaths {
    QString state;
    QString plugins;
    QString templates;
    QString backups;
    QString mcpAudit;

    static AppPaths under(const QString& rootDir, const QString& auditOverride = {});
    static AppPaths fromBases(const QString& stateBase, const QString& dataBase, const QString& auditOverride = {});

    void ensureCreated() const;
    QString projectsRegistry() const;
};
