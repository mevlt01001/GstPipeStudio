// templateflow.cpp – see templateflow.h.
#include "templateflow.h"

#include <QFileInfo>
#include <QMessageBox>

#include "contract.h"
#include "controller.h"
#include "prompt.h"
#include "templatelibrary.h"
#include "templates.h"

TemplateFlow::TemplateFlow(TemplateLibrary& library, QWidget* parent, std::function<void(const QString&)> status)
    : library_(library), parent_(parent), status_(std::move(status)) {}

// "Template changes, what now?" (TEMPLATE_PLAN D17, D30): the change, the projects the template is used in, and four
// answers. Closing the window is Undo: nothing was decided.
void TemplateFlow::askChange(Controller* controller, const QString& id) {
    const QString name = controller->templateOf(id);
    if (name.isEmpty()) return;
    QStringList used;
    for (const QString& project : library_.projectsUsing(name)) used << QFileInfo(project).absolutePath();
    const QString details = "Change: " + controller->lastAction() + "\n\n" +
                            (used.isEmpty() ? QString("No saved project uses this template yet.")
                                            : "Used in:\n  " + used.join("\n  ") + "\n\nUpdating it changes these projects too.");
    enum { Update, AsNew, Detach };
    const int answer = Prompt::ask(parent_, {"templateChange", "Template changes", QString("<b>'%1' template changes</b>").arg(name.toHtmlEscaped()), details,
                                          {{"Update template", "updateTemplate"}, {"Save as new template…", "saveAsNewTemplate", QMessageBox::ActionRole},
                                           {"Detach", "detachTemplate", QMessageBox::ActionRole}, {"Undo", "undoTemplateChange", QMessageBox::RejectRole}}});
    if (answer == Update) {
        controller->keepEditingTemplate(id);
        status_("Editing template " + name + ": the change goes to the library when it collapses or the file is saved.");
    } else if (answer == AsNew) {
        const auto newName = Prompt::text(parent_, "Save as new template", "Name of the new template:", name + " 2");
        QString error;
        if (!newName || !controller->saveTemplateAsNew(id, *newName, &error)) {
            if (!error.isEmpty()) Prompt::error(parent_, "Save as new template", error);
            controller->undo();
        }
    } else if (answer == Detach) {
        controller->detachTemplate(id);
    } else {
        controller->undo();
    }
}

// An opened file holds older versions of templates the library has newer ones of.
void TemplateFlow::askOutdated(Controller* controller, const QStringList& ids) {
    QStringList lines;
    for (const QString& id : ids) {
        const gps::TemplateInstance* t = controller->plan().instance(toStd(id));
        if (!t) continue;
        const QString name = fromStd(t->templateName);
        lines << QString("%1: revision %2 → %3%4").arg(name).arg(t->revision).arg(library_.revision(name))
                     .arg(gps::templates::modified(controller->plan(), t->id) ? "  (its changes here would be lost)" : "");
    }
    if (lines.isEmpty()) return;
    if (Prompt::yes(parent_, "Templates were updated",
                    "The library has newer versions of templates this file uses:\n\n  " + lines.join("\n  ") + "\n\nUse the newer versions?"))
        controller->updateTemplates(ids);
}
