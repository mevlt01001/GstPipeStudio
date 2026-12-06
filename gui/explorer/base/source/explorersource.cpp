// explorersource.cpp – see explorersource.h.
#include "explorersource.h"

#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <algorithm>

#include "appservices.h"
#include "projectfile.h"
#include "settings.h"

using Kind = ExplorerEntry::Kind;
using State = ExplorerEntry::State;

namespace {

constexpr int kDepth = 3;  // deep trees stop after a few levels

ExplorerEntry entry(Kind kind, const QString& origin, const QString& path, const QString& name, State state = State::Ok) {
    ExplorerEntry e;
    e.kind = kind;
    e.origin = origin;
    e.path = path;
    e.name = name;
    e.state = state;
    return e;
}

// The folder's sub-folders, then its files; hidden files and internal .gpsproj manifests are omitted, a .conf opens in a tab.
QList<ExplorerEntry> listFolder(const QString& origin, const QString& dir, int depth) {
    QList<ExplorerEntry> out;
    for (const QFileInfo& f : QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name)) {
        if (f.fileName().startsWith('.')) continue;
        if (f.isDir()) {
            ExplorerEntry folder = entry(Kind::Folder, origin, f.absoluteFilePath(), f.fileName());
            if (depth < kDepth) folder.children = listFolder(origin, f.absoluteFilePath(), depth + 1);
            out << folder;
        } else {
            if (f.suffix() == "gpsproj") continue;
            out << entry(f.suffix() == "conf" ? Kind::Conf : Kind::File, origin, f.absoluteFilePath(), f.fileName());
        }
    }
    return out;
}

// The templates held at a revision older than the library's: an entry holding any is Outdated, and says which.
void markOutdated(ExplorerEntry& e, const QMap<QString, int>& held, const TemplateLibrary& library) {
    QStringList older;
    for (auto it = held.cbegin(); it != held.cend(); ++it) {
        if (library.isNewer(it.key(), it.value())) older << it.key();
    }
    if (older.isEmpty()) return;
    e.state = State::Outdated;
    e.detail = "Uses older revisions of: " + older.join(", ");
}

ExplorerEntry componentEntry(const ComponentInfo& c) {
    ExplorerEntry e = entry(Kind::Component, c.ref.provider, c.ref.id, c.title);
    e.detail = c.description;
    e.componentStatus = c.status;
    if (c.status != ComponentStatus::None) {
        const QStringList details{c.ref.id, c.description, c.hint};
        e.detail = details.join('\n');
    }
    return e;
}

QString folderOf(const QString& conf) { return conf.isEmpty() ? QString() : QFileInfo(conf).absolutePath(); }

}  // namespace

// ---- ExplorerSource

ExplorerEntry ExplorerSource::header(const EditorState& editor) const {
    ExplorerEntry e = entry(Kind::Section, id(), location(editor), label(editor));
    e.detail = tooltip(editor);
    return e;
}

QList<ExplorerAction> ExplorerSource::actions(const ExplorerEntry& e) const {
    if (e.kind == Kind::Section) return sectionActions();
    if (e.kind == Kind::Hint) return {};
    // A conf not on disk: its tab, when one has it open (a new project before its first save, a file deleted under it),
    // can still come to the front.
    if (e.kind == Kind::Conf && !QFileInfo::exists(e.path))
        return e.state == State::Missing ? QList<ExplorerAction>{ExplorerAction::CopyPath} : QList<ExplorerAction>{ExplorerAction::Open, ExplorerAction::CopyPath};
    return rowActions(e);
}

QList<ExplorerAction> ExplorerSource::rowActions(const ExplorerEntry& e) const {
    using A = ExplorerAction;
    switch (e.kind) {
    case Kind::Conf: return {A::Open, A::Run, A::Duplicate, A::Rename, A::Delete, A::Reveal, A::CopyPath};
    case Kind::File: return {A::Rename, A::Delete, A::Reveal, A::CopyPath};
    case Kind::Folder:
        if (e.name != "templates") return {A::NewPipeline, A::NewFolder, A::Delete, A::Reveal, A::CopyPath};
        return {A::Delete, A::Reveal, A::CopyPath};
    case Kind::Project: return {A::Open, A::NewPipeline, A::Delete, A::Reveal, A::CopyPath, A::NewProject};
    default: return {};
    }
}

QList<ExplorerSource*> ExplorerSource::project(AppServices& services, QObject* parent) {
    return {new ProjectSection(services.library(), services.settings(), services.paths().projectsRegistry(), parent)};
}

// The providers that make their components here (the template library makes its own from a selection on the canvas,
// and its components are listed by the Add template picker).
QList<ExplorerSource*> ExplorerSource::plugins(AppServices& services, QObject* parent) {
    QList<ExplorerSource*> out;
    for (IComponentLibrary* lib : services.componentLibraries()) {
        if (!lib->canCreate()) continue;
        if (ComponentCatalog* cat = services.componentCatalog(lib->kind())) out << new ComponentSection(*cat, *lib, parent);
    }
    return out;
}

// ---- ProjectSection

ProjectSection::ProjectSection(const TemplateLibrary& library, const Settings& settings, QString projectsRegistryFile,
                               QObject* parent)
    : ExplorerSource(parent), library_(library), settings_(settings),
      projectsRegistryFile_(std::move(projectsRegistryFile)) {}

QString ProjectSection::pipelineOf(const QString& folder) {
    const QDir dir(folder);
    const QString own = ProjectFile::mainConf(folder);
    if (QFileInfo::exists(own)) return own;
    for (const QString& conf : ProjectFile::load(ProjectFile::pathForConf(own)).confs()) {
        if (QFileInfo::exists(dir.filePath(conf))) return dir.filePath(conf);
    }
    const QStringList confs = dir.entryList({"*.conf"}, QDir::Files, QDir::Name);
    return confs.isEmpty() ? QString() : dir.filePath(confs.first());
}

void ProjectSection::observe(const EditorState& editor) {
    if (const QString front = folderOf(editor.projectConf); !front.isEmpty()) folder_ = front;
    // The project's folder went away with no tab of it open: nothing to show.
    if (!folder_.isEmpty() && !QFileInfo(folder_).isDir()) {
        bool held = false;
        for (const QString& open : editor.openFiles()) held = held || folderOf(open) == folder_;
        if (!held) folder_.clear();
    }
}

QString ProjectSection::location(const EditorState& editor) const {
    if (const QString front = folderOf(editor.projectConf); !front.isEmpty()) return front;
    if (folder_.isEmpty()) return {};
    if (QFileInfo(folder_).isDir()) return folder_;
    for (const QString& open : editor.openFiles()) {
        if (folderOf(open) == folder_) return folder_;
    }
    return {};
}

QString ProjectSection::label(const EditorState& editor) const {
    const QString folder = location(editor);
    return folder.isEmpty() ? QString("Explorer") : QFileInfo(folder).fileName();
}

QList<ExplorerEntry> ProjectSection::entries(const EditorState& editor) const {
    const QString folder = location(editor);
    if (folder.isEmpty()) return {};
    const QString conf = editor.projectConf.isEmpty() || folderOf(editor.projectConf) != folder ? pipelineOf(folder) : editor.projectConf;
    const ProjectFile manifest = ProjectFile::load(ProjectFile::pathForConf(conf.isEmpty() ? ProjectFile::mainConf(folder) : conf));
    QList<ExplorerEntry> out = listFolder(id(), folder, 0);
    for (ExplorerEntry& child : out) {
        if (child.kind == Kind::Conf) markOutdated(child, manifest.templatesOf(child.path), library_);
    }
    // Listed by the manifest or open in a tab, and not on disk: a new project before its first save, a deleted file.
    QStringList expected;
    for (const QString& listed : manifest.confs()) expected << QDir(folder).filePath(listed);
    for (const QString& openFile : editor.openFiles()) {
        if (folderOf(openFile) == folder && !expected.contains(openFile)) expected << openFile;
    }
    for (const QString& missing : std::as_const(expected)) {
        if (!QFileInfo::exists(missing)) out << entry(Kind::Conf, id(), missing, QFileInfo(missing).fileName(), State::Missing);
    }
    return out;
}

QList<ExplorerEntry> ProjectSection::suggestions(const EditorState&) const {
    QStringList folders;
    for (const QString& manifest : ProjectRegistry::projects(projectsRegistryFile_)) folders << QFileInfo(manifest).absolutePath();
    for (const QFileInfo& dir : QDir(settings_.projectsLocation()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time))
        folders << dir.absoluteFilePath();
    folders.removeDuplicates();
    QList<ExplorerEntry> out;
    for (const QString& folder : std::as_const(folders)) {
        const QString conf = pipelineOf(folder);
        if (conf.isEmpty()) continue;
        ExplorerEntry proj = entry(Kind::Project, id(), conf, QFileInfo(folder).fileName());
        proj.detail = folder;
        out << proj;
    }
    return out;
}

QStringList ProjectSection::watched(const EditorState& editor) const {
    const QString folder = location(editor);
    if (folder.isEmpty()) return {settings_.projectsLocation()};  // its suggestions
    QStringList dirs{folder, QDir(folder).filePath("templates")};
    for (const QFileInfo& sub : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) dirs << sub.absoluteFilePath();
    dirs.removeDuplicates();
    return dirs;
}

QList<ExplorerAction> ProjectSection::quickActions() const {
    return {ExplorerAction::NewPipeline, ExplorerAction::NewFolder, ExplorerAction::Refresh};
}

QList<ExplorerAction> ProjectSection::sectionActions() const {
    return {ExplorerAction::NewPipeline, ExplorerAction::NewFolder, ExplorerAction::Reveal, ExplorerAction::CopyPath,
            ExplorerAction::OpenProject, ExplorerAction::NewProject, ExplorerAction::Refresh};
}

// ---- ComponentSection

ComponentSection::ComponentSection(ComponentCatalog& catalog, IComponentLibrary& library, QObject* parent)
    : ExplorerSource(parent), catalog_(catalog), library_(library) {
    connect(&catalog, &ComponentCatalog::changed, this, &ExplorerSource::changed);
}

QString ComponentSection::id() const { return catalog_.kind(); }

QString ComponentSection::label(const EditorState&) const { return catalog_.title(); }

QString ComponentSection::emptyHint() const { return catalog_.emptyHint(); }

void ComponentSection::refresh() { library_.reload(); }

QList<ExplorerEntry> ComponentSection::entries(const EditorState&) const {
    QList<ExplorerEntry> out;
    for (const ComponentInfo& c : catalog_.components()) out << componentEntry(c);
    return out;
}

ExplorerEntry ComponentSection::entryOf(const ComponentCatalog& catalog, const QString& id) {
    for (const ComponentInfo& c : catalog.components()) {
        if (c.ref.id == id) return componentEntry(c);
    }
    ComponentInfo fallback;
    fallback.ref = {catalog.kind(), id};
    fallback.title = id;
    return componentEntry(fallback);
}

QList<ExplorerAction> ComponentSection::actionsOf(const IComponentLibrary& library, const QString& id) {
    QList<ExplorerAction> out;
    for (ComponentAction a : library.actions(id)) {
        switch (a) {
        case ComponentAction::Edit: out << ExplorerAction::Edit; break;
        case ComponentAction::Rename: out << ExplorerAction::Rename; break;
        case ComponentAction::Export: out << ExplorerAction::Export; break;
        case ComponentAction::Delete: out << ExplorerAction::Delete; break;
        case ComponentAction::Place: out << ExplorerAction::AddComponent; break;
        case ComponentAction::EditCode: out << ExplorerAction::EditPluginCode; break;
        case ComponentAction::EditSpec: out << ExplorerAction::EditPluginSpec; break;
        case ComponentAction::Build: out << ExplorerAction::BuildPlugin; break;
        case ComponentAction::CopyAiPrompt: out << ExplorerAction::CopyAiPrompt; break;
        case ComponentAction::ExternalEditor: out << ExplorerAction::OpenPluginEditor; break;
        case ComponentAction::Reveal: out << ExplorerAction::RevealPlugin; break;
        }
    }
    return out;
}

QList<ExplorerAction> ComponentSection::sectionActions() const {
    QList<ExplorerAction> actions;
    if (library_.canCreate()) actions << ExplorerAction::NewPlugin;
    if (library_.canImport()) actions << ExplorerAction::Import;
    return actions << ExplorerAction::Refresh;
}

QList<ExplorerAction> ComponentSection::quickActions() const {
    if (library_.canCreate()) return {ExplorerAction::NewPlugin, ExplorerAction::Refresh};
    return {ExplorerAction::Refresh};
}

QList<ExplorerAction> ComponentSection::rowActions(const ExplorerEntry& e) const { return actionsOf(library_, e.path); }
