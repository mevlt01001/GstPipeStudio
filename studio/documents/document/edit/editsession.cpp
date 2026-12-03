// editsession.cpp – see editsession.h.
#include "editsession.h"

#include <utility>

// A new session matches what it starts from (an empty canvas, or a plan about to be marked saved on load).
EditSession::EditSession(gps::Pipeline& pipeline, QObject* parent)
    : QObject(parent), pipeline_(pipeline), saved_(content(pipeline.graph())), checkedState_(pipeline.editor().state()) {}

bool EditSession::transact(const std::function<bool(gps::Graph&, Edit&)>& change) {
    if (blocked()) return false;
    Edit edit;
    if (!change(pipeline_.editor().begin(), edit)) {
        pipeline_.editor().rollback();
        return false;
    }
    return commit(edit, false);
}

bool EditSession::perform(const gps::IAction& action, const Edit& edit) {
    if (blocked()) return false;
    std::string error;
    if (!pipeline_.editor().execute(action, &error)) {
        if (!error.empty()) emit notice(QString::fromStdString(error));
        return false;
    }
    return commit(edit, false);
}

bool EditSession::replace(const gps::Graph& plan) {
    pipeline_.editor().begin() = plan;
    return commitDraft();
}

bool EditSession::undo() { return step(true); }

bool EditSession::redo() { return step(false); }

bool EditSession::step(bool undo) {
    if (!(undo ? canUndo() : canRedo())) return false;
    if (!(undo ? pipeline_.editor().undo() : pipeline_.editor().redo())) return false;
    return commit({undo ? "Undo" : "Redo"}, true);
}

// A commit that changed nothing is no failure; one the editor refused says why.
bool EditSession::commitDraft() {
    if (!pipeline_.editor().editing()) return true;
    std::string error;
    const bool committed = pipeline_.editor().commit(&error);
    if (!error.empty()) emit notice(QString::fromStdString(error));
    return committed || error.empty();
}

// An edit that says nothing of itself (boxes moved) leaves the last note as it is.
bool EditSession::commit(const Edit& edit, bool restoring) {
    if (!edit.action.isEmpty()) note(edit.action, edit.linking);
    if (!commitDraft()) return false;
    emit committed(edit, restoring);
    return true;
}

std::string EditSession::content(const gps::Graph& plan) {
    gps::Graph copy = plan;
    copy.nextId = 0;
    return copy.toConf();
}

// The editor's state changes with every change of content (positions are not content), so the comparison is made once
// per state.
bool EditSession::modified() const {
    if (detached_) return true;
    const std::uint64_t state = pipeline_.editor().state();
    if (state != checkedState_) {
        differs_ = content(pipeline_.graph()) != saved_;
        checkedState_ = state;
    }
    return differs_;
}

void EditSession::markSaved() {
    saved_ = content(pipeline_.graph());
    checkedState_ = pipeline_.editor().state();
    differs_ = false;
    detached_ = restorable_ = false;
    emit synced();
}

void EditSession::markModified(bool keepAside) {
    if (!detached_ || !keepAside) restorable_ = keepAside;
    detached_ = true;
}

void EditSession::restoreSavePoint() {
    if (detached_ && restorable_) detached_ = restorable_ = false;
}

void EditSession::note(const QString& action, const QString& linking) {
    action_ = action;
    linking_ = linking;
}
