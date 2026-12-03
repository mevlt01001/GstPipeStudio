// backupstore.h – where the hot-exit backups of the open documents are kept, as one document's backup asks it: write
// one, drop one, find one. A backup is the document's content and what it is the content of. The studio's backup service
// answers it; a document knows only this.
#pragma once

#include <QByteArray>
#include <QString>
#include <QUuid>
#include <optional>
#include <utility>

struct Backup {
    Backup(QString id = {}, QString key = {}, QString title = {}, QByteArray base = {}, QString owner = {})
        : id(std::move(id)), key(std::move(key)), title(std::move(title)), base(std::move(base)), owner(std::move(owner)) {}
    QString id;     // "" for a tab to reopen that has no unsaved changes
    QString key;    // its target's session key: "file:…", "template:…", "untitled:N"
    QString title;  // its tab's text when it was written
    QByteArray base;  // the file content the unsaved work was based on, as DocumentRegistry hashes it; empty: none
    QString owner;    // the running application that writes it (BackupService's instance), "" for an older backup
};

class BackupStore {
public:
    virtual ~BackupStore() = default;

    static QString newId() { return QUuid::createUuid().toString(QUuid::Id128); }

    virtual bool write(const Backup& backup, const QByteArray& content) const = 0;  // the content first, then what it is
    virtual void remove(const QString& id) const = 0;
    virtual std::optional<Backup> find(const QString& id) const = 0;  // a backup whose two files are there
};
