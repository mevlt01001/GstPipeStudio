// diskflow.cpp – see diskflow.h.
#include "diskflow.h"

#include <QMessageBox>
#include <QPointer>
#include <QTimer>

#include "controller.h"
#include "document.h"
#include "documentregistry.h"
#include "documenttabs.h"
#include "prompt.h"
#include "savetarget.h"
#include "workspace.h"

// What the user reads about a tab whose file changed: another program wrote it, or another tab saved a newer revision
// of the template it edits to the library.
namespace {

struct ChangeWords {
    QString title, headline, reloaded;
};
ChangeWords wordsFor(const Document* d, DiskChange why) {
    if (why == DiskChange::Library)
        return {"Template updated", d->title() + " has a newer revision, saved from another tab.", d->title() + " has a newer revision from another tab and was reloaded"};
    return {"File changed on disk", d->title() + " was changed on disk by another program.", d->title() + " changed on disk and was reloaded"};
}
}  // namespace

DiskFlow::DiskFlow(Workspace& workspace, Notifier& notifier, std::function<void()> refresh, QObject* parent)
    : QObject(parent), workspace_(workspace), notifier_(notifier), refresh_(std::move(refresh)) {}

// Someone else changed a tab's file: without unsaved work it is read again; with some, the user chooses, when the tab
// is in front. Asked again when a deferred tab comes to the front, it may be clean or saved by then. A busy tab is
// asked once it has finished, once for all the changes meanwhile.
void DiskFlow::changed(Document* d, DiskChange why) {
    workspace_.documentTabs()->refresh(d);                            // a deleted file that is back loses its mark
    refresh_();
    if (!workspace_.registry()->changedSinceRead(d)) return;  // saved or reloaded meanwhile, or back as it was
    if (d->controller()->busy()) {
        whenIdle(d, [this, d, why] { changed(d, why); });
    } else if (!d->controller()->modified()) {
        d->controller()->reload();
        notifier_.notify({NoticeSeverity::Info, "Reloaded from disk", wordsFor(d, why).reloaded, false});
    } else if (d == workspace_.documentTabs()->front()) {
        askReload(d, why);
    } else {
        d->deferChangedOnDisk(why);
    }
}

// The library wrote: a tab editing one of its templates whose file is not what it read was not the writer.
void DiskFlow::libraryWrote() {
    for (Document* d : workspace_.documentTabs()->all()) {
        if (!d->controller()->target().libraryTemplate().isEmpty() && workspace_.registry()->catchUp(d)) changed(d, DiskChange::Library);
    }
}

// Opened, not run: the event loop goes on (saves, runs, the watcher) while it waits.
void DiskFlow::askReload(Document* d, DiskChange why) {
    const ChangeWords words = wordsFor(d, why);
    QPointer<Document> asked(d);
    Prompt::askLater(workspace_.dialogParent(), {"changedOnDisk", words.title, words.headline, "Reload it and lose your changes, or keep your version?",
                            {{"Reload", "reloadFromDisk", QMessageBox::DestructiveRole}, {"Keep mine", "keepMine", QMessageBox::RejectRole}},
                            1, QMessageBox::Warning},
                     [this, asked](int answer) {
        if (!asked) return;
        if (answer == 0) whenIdle(asked, [asked] { if (asked) asked->controller()->reload(); });  // a validation may still run
        else workspace_.registry()->accept(asked);
    });
}

void DiskFlow::whenIdle(Document* d, const std::function<void()>& then) {
    if (!d->controller()->busy()) {
        then();
    } else if (d->startWaiting()) {
        QTimer::singleShot(DocumentRegistry::kSettleMs, d, [this, d, then] {
            d->stopWaiting();
            whenIdle(d, then);
        });
    }
}
