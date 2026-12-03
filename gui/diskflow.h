// diskflow.h – a tab's file changed under it: read again when the tab has nothing unsaved, else the user chooses
// (Reload, Keep mine) when the tab is in front; a busy tab is asked once it has finished.
#pragma once

#include <QObject>
#include <functional>

#include "diskchange.h"

class Document;
class Notifier;
class Workspace;

class DiskFlow : public QObject {
    Q_OBJECT
public:
    // refresh: the window shows the state again (its title, the Explorer).
    DiskFlow(Workspace& workspace, Notifier& notifier, std::function<void()> refresh, QObject* parent = nullptr);

    void changed(Document* document, DiskChange why);  // the registry, or a deferred tab coming to the front
    void libraryWrote();  // a template a tab edits may have a newer revision, saved from another tab

private:
    void askReload(Document* document, DiskChange why);
    void whenIdle(Document* document, const std::function<void()>& then);

    Workspace& workspace_;
    Notifier& notifier_;
    std::function<void()> refresh_;
};
