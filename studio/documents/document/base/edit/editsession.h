// editsession.h – the one way a document changes. An edit is one transaction on a draft of the plan, or one gps action;
// either way it is one undo step, noted for the support report, and refused while editing is blocked (a run, a file
// opening, a cancel: the one guard). It also keeps the save point: the plan's content at the last save or load. A
// document is modified exactly while its content differs from it, however it got there: undoing back, or deleting what
// was added, clears the mark; emptying a saved file sets it.
#pragma once

#include <QObject>
#include <QString>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>

#include "pipeline.h"

class EditSession : public QObject {
    Q_OBJECT
public:
    // What one user edit says about itself; its change fills it in.
    struct Edit {
        QString action, linking;    // for the support report
        QString touched;            // the element it concerned: the suspect when the validator dies
        bool presentation = false;  // groups and positions only: committed without any validation
    };

    explicit EditSession(gps::Pipeline& pipeline, QObject* parent = nullptr);

    // The guard: why editing is blocked now, "" when it is not. Every edit, undo and redo asks it.
    void setBlocker(std::function<QString()> why) { blocker_ = std::move(why); }
    QString blockedReason() const { return blocker_ ? blocker_() : QString(); }
    bool blocked() const { return !blockedReason().isEmpty(); }

    // Refused while blocked or when change returns false (nothing happened, the draft is dropped); otherwise one undo
    // step, noted, and committed() says so.
    bool transact(const std::function<bool(gps::Graph&, Edit&)>& change);
    bool perform(const gps::IAction& action, const Edit& edit);  // a gps action as one edit; its refusal is a notice
    bool canUndo() const { return pipeline_.editor().canUndo() && !blocked(); }
    bool canRedo() const { return pipeline_.editor().canRedo() && !blocked(); }
    bool undo();
    bool redo();
    // The whole plan replaced as one undo step (an earlier version, an import); the caller follows it up, so nothing is
    // signalled. False when the editor refused it (said in a notice).
    bool replace(const gps::Graph& plan);

    // ---- the save point
    bool modified() const;  // its content is not what was last saved or loaded, or its file went away
    void markSaved();       // it matches its file now: saved, opened, reloaded, or new
    // It no longer does, whatever the undo history says (its file was deleted, a backup came back). keepAside: the save
    // point is kept for restoreSavePoint (the deleted file may come back as it was).
    void markModified(bool keepAside = false);
    void restoreSavePoint();  // the save point markModified kept aside, when nothing was saved or loaded since

    // ---- what the support report says the user did last
    void note(const QString& action, const QString& linking = QString());
    QString lastAction() const { return action_; }
    QString lastLinking() const { return linking_; }

signals:
    // An edit, undo or redo is in the plan now; restoring: it was undo or redo (going back is not an edit to follow).
    void committed(const EditSession::Edit& edit, bool restoring);
    void notice(const QString& text);
    void synced();  // markSaved

private:
    bool commitDraft();                             // the draft becomes the plan; a refusal is a notice
    bool commit(const Edit& edit, bool restoring);  // noted, the draft committed, committed() follows
    bool step(bool undo);

    // What a plan holds, as its text form without the next-name counter: adding and deleting an element moves the
    // counter but leaves the plan as it was.
    static std::string content(const gps::Graph& plan);

    gps::Pipeline& pipeline_;
    std::function<QString()> blocker_;
    std::string saved_;           // the content at the last save or load
    bool detached_ = false;       // markModified: modified whatever the content says
    bool restorable_ = false;     // restoreSavePoint may lift detached_
    mutable std::uint64_t checkedState_ = std::numeric_limits<std::uint64_t>::max();  // the editor state compared last
    mutable bool differs_ = false;                                                     // and what it gave
    QString action_, linking_;
};
