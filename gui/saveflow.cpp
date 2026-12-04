// saveflow.cpp – see saveflow.h.
#include "saveflow.h"
#include "projecttarget.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QStatusBar>
#include <QTimer>

#include "appservices.h"
#include "controller.h"
#include "document.h"
#include "documentregistry.h"
#include "documenttabs.h"
#include "logpanel.h"
#include "workspace.h"
#include "newprojectdialog.h"
#include "pipelinefiledialog.h"
#include "prompt.h"
#include "savetarget.h"
#include "settings.h"

SaveFlow::SaveFlow(AppServices& services, Workspace& workspace, Notifier& notifier, QObject* parent)
    : QObject(parent), services_(services), workspace_(workspace), notifier_(notifier) {}

bool SaveFlow::save(Document* d) {
    Controller* c = d->controller();
    if (!c->target().needsDestination()) return overwrite(d) && report(d, c->save());
    workspace_.documentTabs()->activate(d);  // the project asked for is this tab's
    const QString conf = NewProjectDialog::ask(services_.settings(), workspace_.dialogParent(), workspace_.documentTabs()->openFiles());
    return !conf.isEmpty() && report(d, c->saveAs(services_.projectTarget(conf)));
}

bool SaveFlow::saveAs(Document* d, const QString& path) {
    QString file = path;
    if (file.isEmpty()) file = PipelineFileDialog::choose(workspace_.dialogParent(), true, d->path().isEmpty() ? services_.settings().lastDir() : d->path());
    if (file.isEmpty()) return false;
    if (!file.endsWith(".conf")) file += ".conf";
    if (const Document* other = workspace_.documentTabs()->find(ProjectConfTarget::keyFor(file)); other && other != d) {
        Prompt::error(workspace_.dialogParent(), "Save as", QFileInfo(file).fileName() + " is open in another tab: save it there, or close that tab first.");
        return false;  // a file opens once
    }
    return report(d, d->controller()->saveAs(services_.projectTarget(file)));
}

// A tab that cannot be saved now (it runs, or a file opens in it) is passed over and named, not a stop.
bool SaveFlow::saveAll(const QList<Document*>& documents) {
    QStringList skipped;
    for (Document* d : documents) {
        if (!d->controller()->modified()) continue;
        if (const QString why = d->controller()->saveBlockedReason(); !why.isEmpty()) {
            skipped << d->title() + " (" + why.toLower() + ")";
        } else if (!save(d)) {
            return false;
        }
    }
    if (!skipped.isEmpty()) notifier_.notify({NoticeSeverity::Warning, "Some tabs were not saved", skipped.join(", "), false});
    return skipped.isEmpty();
}

bool SaveFlow::confirmClose(const QList<Document*>& documents) {
    QList<Document*> unsaved;
    for (Document* d : documents) {
        if (d->controller()->modified()) unsaved << d;
    }
    if (unsaved.isEmpty()) return true;
    if (unsaved.size() == 1) workspace_.documentTabs()->activate(unsaved.first());
    switch (ask(unsaved)) {
    case Answer::Save:
        for (Document* d : unsaved) stopForSave(d);
        return saveAll(unsaved);
    case Answer::Discard: return true;
    case Answer::Cancel: break;
    }
    return false;
}

// As editors ask: about the one tab by name, or about several in one list.
SaveFlow::Answer SaveFlow::ask(const QList<Document*>& unsaved) const {
    const bool one = unsaved.size() == 1;
    QStringList titles;
    for (const Document* d : unsaved) titles << d->title();
    const int answer = Prompt::ask(workspace_.dialogParent(), {"saveChanges", "Unsaved changes",
        one ? "Do you want to save the changes you made to " + titles.first() + "?"
            : QString("Do you want to save the changes to the following %1 files?").arg(unsaved.size()),
        (one ? QString() : titles.join("\n") + "\n\n") + "Your changes will be lost if you don't save them.",
        {{one ? "Save" : "Save all", "saveChangesSave"}, {"Don't save", "saveChangesDiscard", QMessageBox::DestructiveRole}, Prompt::cancel()},
        0, QMessageBox::Warning});
    return answer == 0 ? Answer::Save : answer == 1 ? Answer::Discard : Answer::Cancel;
}

// Closing stops a tab's run and monitor anyway: on the way out they stop first, and Save waits until they have.
void SaveFlow::stopForSave(Document* d) const {
    Controller* c = d->controller();
    c->stopAll();
    if (c->saveBlockedReason().isEmpty()) return;
    QEventLoop wait;
    QTimer::singleShot(kStopWaitMs, &wait, &QEventLoop::quit);
    connect(c, &Controller::changed, &wait, [c, &wait] {
        if (c->saveBlockedReason().isEmpty()) wait.quit();
    });
    wait.exec();
}

bool SaveFlow::overwrite(Document* d) const {
    if (!workspace_.registry()->changedSinceRead(d)) return true;
    workspace_.documentTabs()->activate(d);
    return Prompt::ask(workspace_.dialogParent(), {"changedOnDiskSave", "File changed on disk", d->title() + " was changed on disk by another program.",
                                 "Overwrite it with your version?", {{"Overwrite", "overwriteOnDisk"}, Prompt::cancel()}, 0,
                                 QMessageBox::Warning}) == 0;
}

bool SaveFlow::report(Document* d, const SaveResult& r) const {
    if (r.ok) return true;
    notifier_.notify({NoticeSeverity::Error, "Save failed", r.error, true});
    d->log()->append(r.error);
    return false;
}
