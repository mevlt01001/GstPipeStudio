// projecttarget.h – a project's conf as a save target: what a document saved into a project writes.
#pragma once

#include <QString>
#include <QStringList>

#include "savetarget.h"

class Settings;

// A project's conf: the file in the reference form, a copy of every template it uses in its templates/ folder, the
// project manifest, the projects registry, the version history and the recent files.
class ProjectConfTarget final : public SaveTarget {
public:
    static constexpr const char* kKind = "file";
    explicit ProjectConfTarget(const QString& confPath, QString templatesLibraryDir = {},
                               QString projectsRegistryFile = {}, Settings* settings = nullptr);
    static QString keyFor(const QString& confPath);

    QString title() const override;
    QString path() const override { return path_; }
    QString sessionKey() const override { return keyFor(path_); }
    QString projectConf() const override { return path_; }
    QStringList templateFolders() const override;
    void opened() override;
    SaveResult write(const gps::Graph& plan) override;

private:
    QString path_;  // absolute
    QString templatesLibraryDir_;
    QString projectsRegistryFile_;
    Settings* settings_ = nullptr;
};
