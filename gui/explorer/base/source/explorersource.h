// explorersource.h – a section of the Explorer. Every section answers the same questions: its header, its rows, what
// it says while it is empty, the folders whose changes it shows and what its rows' menus offer. A view of the window is
// an Explorer over its sections: the Explorer view is the open project's folder (a template is a project too: its
// copies are in the project's templates/), the Plugins view is the custom plugins. A new kind of thing to show is a
// new section and nothing else.
#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

#include "explorerentry.h"

class AppServices;
class ComponentCatalog;
class IComponentLibrary;
class Settings;
class TemplateLibrary;

// What a menu of the Explorer can do; FileOperations carries each one out.
enum class ExplorerAction {
    Open, Edit, Run, Duplicate, Rename, Delete, Export, Import, Reveal, CopyPath, NewPipeline, NewProject, Refresh,
    NewPlugin, AddComponent, EditPluginCode, EditPluginSpec, BuildPlugin, CopyAiPrompt, OpenPluginEditor, RevealPlugin,
    OpenProject, NewFolder
};

class ExplorerSource : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;  // ExplorerEntry::origin of its rows
    virtual QString label(const EditorState& editor) const = 0;
    virtual QString tooltip(const EditorState&) const { return QString(); }
    virtual QList<ExplorerEntry> entries(const EditorState& editor) const = 0;
    virtual QString emptyHint() const = 0;
    virtual QStringList watched(const EditorState&) const { return {}; }  // folders whose changes it shows
    virtual QList<ExplorerAction> quickActions() const { return {}; }  // the buttons of its header
    virtual void refresh() {}  // Refresh: reads again what it does not watch
    // The window's state changed: Explorer::present tells every section before it asks anything. A section that
    // remembers across states takes note here; its queries answer from their argument and what it noted.
    virtual void editorChanged(const EditorState&) {}
    virtual QString location(const EditorState&) const { return QString(); }  // the folder its header stands for
    // Nothing to show until the user opens something: the view offers idleActions and suggestions instead of rows.
    virtual bool idle(const EditorState&) const { return false; }
    virtual QList<ExplorerAction> idleActions() const { return {}; }
    virtual QList<ExplorerEntry> suggestions(const EditorState&) const { return {}; }

    ExplorerEntry header(const EditorState& editor) const;  // its header row
    QList<ExplorerAction> actions(const ExplorerEntry& entry) const;  // the menu of a row or of its header

    static QList<ExplorerSource*> project(AppServices& services, QObject* parent);  // the Explorer view's
    static QList<ExplorerSource*> plugins(AppServices& services, QObject* parent);  // the Plugins view's

signals:
    void changed();  // what it shows changed without a folder telling (a provider wrote)

protected:
    virtual QList<ExplorerAction> sectionActions() const { return {ExplorerAction::Refresh}; }
    virtual QList<ExplorerAction> rowActions(const ExplorerEntry& entry) const;  // by kind: what files offer
};

// The open project: the front tab's folder, kept while the front tab has none (an untitled canvas, a library template).
// Its rows are the folder as it is on disk, with the confs its manifest lists that are missing; with no project open it
// suggests the projects it knows: the folders of the projects location and the ones the registry remembers.
class ProjectSection : public ExplorerSource {
    Q_OBJECT
public:
    ProjectSection(const TemplateLibrary& library, const Settings& settings, QString projectsRegistryFile,
                   QObject* parent);

    QString id() const override { return "project"; }
    QString label(const EditorState& editor) const override;
    QString tooltip(const EditorState& editor) const override { return location(editor); }
    QList<ExplorerEntry> entries(const EditorState& editor) const override;
    QString emptyHint() const override { return "This project folder is empty"; }
    QStringList watched(const EditorState& editor) const override;
    QList<ExplorerAction> quickActions() const override;
    void editorChanged(const EditorState& editor) override;  // notes the front tab's project folder
    QString location(const EditorState& editor) const override;
    bool idle(const EditorState& editor) const override { return location(editor).isEmpty(); }
    QList<ExplorerAction> idleActions() const override { return {ExplorerAction::OpenProject, ExplorerAction::NewProject}; }
    QList<ExplorerEntry> suggestions(const EditorState& editor) const override;

    // The pipeline a folder opens with: <folder>/<folder name>.conf, else the first its manifest lists, else its first
    // conf; "" when it has none.
    static QString pipelineOf(const QString& folder);

protected:
    QList<ExplorerAction> sectionActions() const override;

private:
    const TemplateLibrary& library_;
    const Settings& settings_;
    QString projectsRegistryFile_;
    QString noted_;  // the last front tab's project folder: shown while the front tab has none
};

// A component provider's components: the template library, the plugins.
class ComponentSection : public ExplorerSource {
    Q_OBJECT
public:
    ComponentSection(ComponentCatalog& catalog, IComponentLibrary& library, QObject* parent);

    QString id() const override;
    QString label(const EditorState&) const override;
    QList<ExplorerEntry> entries(const EditorState& editor) const override;
    QString emptyHint() const override;
    void refresh() override;
    QList<ExplorerAction> quickActions() const override;

    // A component's row, and what its menu offers: what its library supports.
    static ExplorerEntry entryOf(const ComponentCatalog& catalog, const QString& id);
    static QList<ExplorerAction> actionsOf(const IComponentLibrary& library, const QString& id);

protected:
    QList<ExplorerAction> sectionActions() const override;
    QList<ExplorerAction> rowActions(const ExplorerEntry& entry) const override;

private:
    ComponentCatalog& catalog_;
    IComponentLibrary& library_;
};
