// projecttarget.cpp – see projecttarget.h.
#include "projecttarget.h"

#include <QFileInfo>
#include <utility>

#include "conf.h"
#include "contract.h"
#include "projectfile.h"
#include "settings.h"
#include "versionhistory.h"

ProjectConfTarget::ProjectConfTarget(const QString& confPath, QString templatesLibraryDir,
                                     QString projectsRegistryFile, Settings* settings)
    : path_(QFileInfo(confPath).absoluteFilePath()), templatesLibraryDir_(std::move(templatesLibraryDir)),
      projectsRegistryFile_(std::move(projectsRegistryFile)), settings_(settings) {}

QString ProjectConfTarget::keyFor(const QString& confPath) { return key(kKind, QFileInfo(confPath).absoluteFilePath()); }

QString ProjectConfTarget::title() const { return QFileInfo(path_).fileName(); }

// Its own copies first: an earlier version is read from elsewhere, and still finds them.
QStringList ProjectConfTarget::templateFolders() const {
    QStringList out{ProjectFile::templatesFolder(path_)};
    if (!templatesLibraryDir_.isEmpty()) out << templatesLibraryDir_;
    return out;
}

void ProjectConfTarget::opened() { ProjectFile::opened(path_, projectsRegistryFile_); }

SaveResult ProjectConfTarget::write(const gps::Graph& plan) {
    gps::Graph saved = plan;
    saved.name = toStd(QFileInfo(path_).completeBaseName());
    const auto keepHistory = [this](const std::string& replacement, std::string* error) {
        QString reason;
        const bool kept = VersionHistory::keep(path_, QByteArray::fromStdString(replacement), &reason, templateFolders());
        if (!kept && error) *error = toStd(reason);
        return kept;
    };
    std::string failure;
    if (!gps::conf::saveProject(saved, toStd(path_), &failure, keepHistory))
        return SaveResult::failed("Unable to save: " + fromStd(failure));
    ProjectFile project = ProjectFile::load(ProjectFile::pathForConf(path_));
    project.record(path_, saved);
    QString metadataError;
    if (!project.save(&metadataError) || !ProjectRegistry::remember(projectsRegistryFile_, project.path(), &metadataError))
        return SaveResult::partial(path_, "Saved " + path_ + ". Unable to update project metadata: " + metadataError);
    if (settings_) settings_->addRecent(path_);
    return SaveResult::written(path_);
}
