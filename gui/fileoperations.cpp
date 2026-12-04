// fileoperations.cpp – see fileoperations.h.
#include "fileoperations.h"
#include "projecttarget.h"
#include "conf.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QUrl>

#include "appservices.h"
#include "controller.h"
#include "document.h"
#include "documenttabs.h"
#include "explorerlook.h"
#include "workspace.h"
#include "newprojectdialog.h"
#include "projectfile.h"
#include "pluginstudio.h"
#include "prompt.h"
#include "savetarget.h"
#include "settings.h"
#include "versionhistory.h"

using Kind = ExplorerEntry::Kind;

namespace {

// The manifest of a conf's project, changed by edit and written when edit changed it (the conf is listed).
void editManifest(const QString& conf, const std::function<bool(ProjectFile&)>& edit) {
    ProjectFile manifest = ProjectFile::load(ProjectFile::pathForConf(conf));
    if (edit(manifest)) manifest.save();
}

}  // namespace

FileOperations::FileOperations(AppServices& services, Workspace& workspace, Notifier& notifier, QObject* parent)
    : QObject(parent), services_(services), workspace_(workspace), notifier_(notifier),
      plugins_(new PluginStudio(services.plugins(), workspace, notifier, this)) {
    libraryFiles_.insert(services.plugins().kind(), {
        [this] { plugins_->importPlugin(); },
        [this](const QString& id) { plugins_->exportPlugin(id); },
        [this](const QString& id) { return plugins_->closeEditor(id); },
    });
    // Renamed anywhere (here, the picker, a test), a component's tab follows: it saves under the new name.
    for (IComponentLibrary* library : services.componentLibraries()) {
        library->onRenamed(this, [this, kind = library->kind()](const QString& from, const QString& to) {
            IComponentDocuments* docs = services_.componentDocuments(kind);
            const ComponentCatalog* catalog = services_.componentCatalog(kind);
            if (!docs || !catalog) return;
            rebind(ComponentSection::entryOf(*catalog, from).key(),
                   docs->documentTarget(to, IComponentDocuments::DocumentAccess::Restore));
        });
    }
}

void FileOperations::run(ExplorerAction action, const ExplorerEntry& entry) {
    switch (action) {
    case ExplorerAction::Open:
    case ExplorerAction::Edit: open(entry); break;
    case ExplorerAction::Run: runPipeline(entry); break;
    case ExplorerAction::Duplicate: duplicateFile(entry); break;
    case ExplorerAction::Rename:
        if (const auto to = Prompt::text(workspace_.dialogParent(), "Rename", "New name of " + entry.name, entry.name)) rename(entry, *to);
        break;
    case ExplorerAction::Delete: remove(entry); break;
    case ExplorerAction::Export: exportComponent(entry); break;
    case ExplorerAction::Import: importInto(entry.origin); break;
    case ExplorerAction::Reveal: reveal(entry); break;
    case ExplorerAction::CopyPath: copyPath(entry); break;
    case ExplorerAction::NewPipeline: newPipeline(entry); break;
    case ExplorerAction::NewProject: newProject(); break;
    case ExplorerAction::NewPlugin: newPlugin(); break;
    case ExplorerAction::AddComponent: plugins_->insert(entry.path); break;
    case ExplorerAction::EditPluginCode: plugins_->edit(entry.path); break;
    case ExplorerAction::EditPluginSpec: plugins_->editSpec(entry.path); break;
    case ExplorerAction::BuildPlugin: plugins_->build(entry.path); break;
    case ExplorerAction::CopyAiPrompt: plugins_->copyPrompt(entry.path); break;
    case ExplorerAction::OpenPluginEditor: plugins_->openExternal(entry.path); break;
    case ExplorerAction::RevealPlugin: plugins_->reveal(entry.path); break;
    case ExplorerAction::OpenProject: openProject(); break;
    case ExplorerAction::NewFolder: newFolder(entry); break;
    case ExplorerAction::Refresh: break;  // the Explorer's own: it reads its sections again
    }
}

void FileOperations::popup(const QList<ExplorerAction>& actions, const ExplorerEntry& entry, const QPoint& at, const Own& own) {
    if (actions.isEmpty()) return;
    auto* menu = new QMenu(workspace_.dialogParent());
    menu->setObjectName("explorerMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (ExplorerAction action : actions) {
        if (action == ExplorerAction::Delete || action == ExplorerAction::NewPipeline ||
            action == ExplorerAction::OpenProject || action == ExplorerAction::Refresh)
            menu->addSeparator();
        menu->addAction(ExplorerLook::actionText(action, entry), this, [this, action, entry, own] {
            if (!own || !own(action)) run(action, entry);
        })->setObjectName(ExplorerLook::actionName(action));
    }
    menu->popup(at);
}

void FileOperations::componentMenu(const ComponentRef& component, const QPoint& at) {
    const IComponentLibrary* library = services_.componentLibrary(component.provider);
    const ComponentCatalog* catalog = services_.componentCatalog(component.provider);
    if (library && catalog)
        popup(ComponentSection::actionsOf(*library, component.id), ComponentSection::entryOf(*catalog, component.id), at);
}

void FileOperations::open(const ExplorerEntry& entry) {
    if (entry.kind == Kind::Conf || entry.kind == Kind::Project) workspace_.openFile(entry.path);
    else if (entry.kind == Kind::Component) workspace_.openComponent({entry.origin, entry.path});
}

QString FileOperations::nameError(const ExplorerEntry& entry, const QString& wanted) const {
    if (entry.kind == Kind::Component) {
        const IComponentLibrary* library = services_.componentLibrary(entry.origin);
        return library ? library->nameError(entry.path, wanted) : "There is no such component.";
    }
    const QString name = wanted.trimmed();
    if (name.isEmpty()) return "Give it a name.";
    if (name.contains('/') || name == "." || name == "..") return "A name cannot contain / or be . or ..";
    if (entry.kind == Kind::Conf && !name.endsWith(".conf")) return "A pipeline file keeps its .conf ending.";
    if (name != entry.name && QFileInfo::exists(QFileInfo(entry.path).dir().filePath(name))) return name + " already exists here.";
    return QString();
}

bool FileOperations::rename(const ExplorerEntry& entry, const QString& wanted) {
    if (const QString why = nameError(entry, wanted); !why.isEmpty()) {
        fail("Rename", why);
        return false;
    }
    QString renamed, error;
    IComponentLibrary* library = entry.kind == Kind::Component ? services_.componentLibrary(entry.origin) : nullptr;
    const bool ok = library ? library->rename(entry.path, wanted, &renamed, &error) : renameFile(entry, wanted.trimmed());
    if (!ok && library) fail("Rename", error);
    if (ok) emit wrote();
    return ok;
}

// Its version history goes with it; a conf's manifest entry follows, and its tab saves to the new file.
bool FileOperations::renameFile(const ExplorerEntry& entry, const QString& name) {
    const QString to = QFileInfo(entry.path).dir().filePath(name);
    if (to == entry.path) return true;
    if (!QFile::rename(entry.path, to)) {
        fail("Rename", "Unable to rename " + entry.name + " to " + name + ".");
        return false;
    }
    QDir().rename(VersionHistory::folderFor(entry.path), VersionHistory::folderFor(to));
    if (entry.kind != Kind::Conf) return true;
    editManifest(entry.path, [&](ProjectFile& manifest) { return manifest.rename(entry.path, to); });
    rebind(entry.key(), services_.projectTarget(to));
    return true;
}

bool FileOperations::remove(const ExplorerEntry& entry) {
    QStringList unsaved;
    for (const Document* d : tabsOf(entry)) {
        if (d->controller()->modified()) unsaved << d->title();
    }
    IComponentLibrary* library = entry.kind == Kind::Component ? services_.componentLibrary(entry.origin) : nullptr;
    QStringList notes;
    if (library) notes << library->removalNote(entry.path);
    if (!unsaved.isEmpty()) notes << "Open with unsaved changes: " + unsaved.join(", ") + ". The tab keeps them, marked deleted.";
    notes.removeAll(QString());
    const QString question = library ? "Delete the " + entry.origin + " " + entry.name + " from the library? It goes to the trash."
                             : entry.isFolder() ? "Move " + entry.name + " and everything in it to the trash?"
                                                : "Move " + entry.name + " to the trash?";
    const Prompt::Question ask{"confirmDelete", "Delete", question, notes.join("\n\n"),
                               {{"Move to trash", "moveToTrash", QMessageBox::DestructiveRole}, Prompt::cancel()}, 1,
                               unsaved.isEmpty() ? QMessageBox::Question : QMessageBox::Warning};
    if (Prompt::ask(workspace_.dialogParent(), ask) != 0) return false;

    const auto flow = libraryFiles_.constFind(entry.origin);
    if (flow != libraryFiles_.constEnd() && !flow->close(entry.path)) return false;
    const bool removed = library ? library->remove(entry.path) : QFile::moveToTrash(entry.location());
    if (!removed) {
        fail("Delete", "Unable to move " + entry.name + " to the trash.");
        return false;
    }
    if (entry.kind == Kind::Conf)  // it leaves its project
        editManifest(entry.path, [&](ProjectFile& manifest) { return manifest.forget(entry.path); });
    emit wrote();
    return true;
}

// A file shows its folder: the file managers do not agree on how to point at one file.
void FileOperations::reveal(const ExplorerEntry& entry) {
    const bool folder = entry.isFolder() || entry.kind == Kind::Section;
    opener_->open(QUrl::fromLocalFile(folder ? entry.location() : QFileInfo(entry.location()).absolutePath()));
}

void FileOperations::copyPath(const ExplorerEntry& entry) {
    if (QClipboard* clipboard = QGuiApplication::clipboard()) clipboard->setText(entry.location());
}

void FileOperations::exportComponent(const ExplorerEntry& entry) {
    const auto flow = libraryFiles_.constFind(entry.origin);
    if (flow != libraryFiles_.constEnd()) return flow->exportTo(entry.path);
    const IComponentLibrary* library = services_.componentLibrary(entry.origin);
    if (!library) return;
    const QString file = QFileDialog::getSaveFileName(workspace_.dialogParent(), "Export " + entry.origin, QDir::home().filePath(entry.path + ".conf"), "Templates (*.conf)");
    QString error;
    if (!file.isEmpty() && !library->exportTo(entry.path, file, &error)) fail("Export " + entry.origin, error);
}

void FileOperations::importInto(const QString& providerKind) {
    const auto flow = libraryFiles_.constFind(providerKind);
    if (flow != libraryFiles_.constEnd()) return flow->import();
    IComponentLibrary* library = services_.componentLibrary(providerKind);
    if (!library || !library->canImport()) return;
    const QString file = QFileDialog::getOpenFileName(workspace_.dialogParent(), "Import " + providerKind, QDir::homePath(), "Templates (*.conf)");
    if (file.isEmpty()) return;
    QString error;
    if (library->importFrom(file, &error).isEmpty()) fail("Import " + providerKind, error);
    else emit wrote();
}

// Asks its name; nothing is written yet: the first save makes the folder.
void FileOperations::newPlugin() { plugins_->create(); }
bool FileOperations::closePluginEditors() { return plugins_->closeEditors(); }

void FileOperations::newProject() {
    const QString conf = NewProjectDialog::ask(services_.settings(), workspace_.dialogParent(), workspace_.documentTabs()->openFiles());
    if (!conf.isEmpty()) workspace_.documentTabs()->target()->controller()->newPlan(services_.projectTarget(conf));
}

// A folder of the user's: a GstPipeStudio project, or any folder of pipelines; it opens with its pipeline.
void FileOperations::openProject() {
    const QString folder = QFileDialog::getExistingDirectory(workspace_.dialogParent(), "Open project folder", services_.settings().projectsLocation());
    if (folder.isEmpty()) return;
    const QString conf = ProjectSection::pipelineOf(folder);
    if (conf.isEmpty()) return fail("Open project folder", QFileInfo(folder).fileName() + " has no pipeline (.conf) to open.");
    workspace_.openFile(conf);
}

// A name for something new in folder, with its ending (".conf"): asked, trimmed, checked; nothing when the user gave
// none or it cannot be.
std::optional<QString> FileOperations::askName(const QString& title, const QString& label, const QString& folder, const QString& ending) const {
    const auto raw = Prompt::text(workspace_.dialogParent(), title, label);
    if (!raw || raw->trimmed().isEmpty()) return std::nullopt;
    QString name = raw->trimmed();
    if (!ending.isEmpty() && !name.endsWith(ending)) name += ending;
    if (name.contains('/') || name == "." || name == "..") {
        fail(title, "A name cannot contain / or be . or ..");
        return std::nullopt;
    }
    if (QFileInfo::exists(QDir(folder).filePath(name))) {
        fail(title, name + " already exists here.");
        return std::nullopt;
    }
    return name;
}

void FileOperations::newPipeline(const ExplorerEntry& parentEntry) {
    const QString folder = parentEntry.location();
    if (folder.isEmpty()) return;
    if (const auto name = askName("New pipeline", "Pipeline name:", folder, ".conf"))
        workspace_.documentTabs()->target()->controller()->newPlan(services_.projectTarget(QDir(folder).filePath(*name)));
}

void FileOperations::newFolder(const ExplorerEntry& parentEntry) {
    const QString folder = parentEntry.location();
    if (folder.isEmpty()) return;
    const auto name = askName("New folder", "Folder name:", folder);
    if (!name) return;
    if (!QDir(folder).mkdir(*name)) return fail("New folder", "Could not make " + *name + " here.");
    emit wrote();
}

void FileOperations::duplicateFile(const ExplorerEntry& entry) {
    if (entry.kind != Kind::Conf || !QFileInfo::exists(entry.path)) return;
    const QFileInfo info(entry.path);
    const QString base = info.completeBaseName();
    QString copyPath = info.dir().filePath(base + "_copy.conf");
    for (int n = 2; QFileInfo::exists(copyPath); ++n)
        copyPath = info.dir().filePath(QString("%1_copy%2.conf").arg(base).arg(n));
    if (!QFile::copy(entry.path, copyPath)) {
        fail("Duplicate", "Unable to copy " + entry.name + ".");
        return;
    }
    gps::Graph copy;
    std::string error;
    if (gps::conf::read(QString::fromUtf8([&] { QFile f(copyPath); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }()).toStdString(), &copy, &error)) {
        editManifest(copyPath, [&](ProjectFile& manifest) {
            manifest.record(copyPath, copy);
            return true;
        });
    }
    emit wrote();
    workspace_.openFile(copyPath);
}

void FileOperations::runPipeline(const ExplorerEntry& entry) {
    if (entry.kind != Kind::Conf) return;
    workspace_.openFile(entry.path);
    Controller* c = workspace_.documentTabs()->front()->controller();
    if (c->canRun()) c->run();
    else {
        c->refresh();
        notifier_.notify({NoticeSeverity::Info, "Validating pipeline", "Validation started before running.", false});
    }
}

QList<Document*> FileOperations::tabsOf(const ExplorerEntry& entry) const {
    QList<Document*> out;
    const QString where = entry.location();
    for (Document* d : workspace_.documentTabs()->all()) {
        const QString path = d->path();
        const bool inside = !where.isEmpty() && !path.isEmpty() && (path == where || path.startsWith(where + "/"));
        if (inside || (entry.kind == Kind::Component && d->shows(entry.key()))) out << d;
    }
    return out;
}

void FileOperations::rebind(const QString& key, std::unique_ptr<SaveTarget> target) {
    if (!target) return;
    for (Document* d : workspace_.documentTabs()->all()) {
        if (d->shows(key)) {
            d->controller()->setTarget(std::move(target));
            return;
        }
    }
}

void FileOperations::fail(const QString& title, const QString& text) const { Prompt::error(workspace_.dialogParent(), title, text); }
