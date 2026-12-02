// templateflow.h – the questions a template asks in the front tab: when an edit changes a template copy (update the
// template, save it as a new one, detach the copy, or undo), and when a file holds older revisions than the library.
#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class Controller;
class QWidget;
class TemplateLibrary;

class TemplateFlow {
public:
    // status: a short line for the status bar.
    TemplateFlow(TemplateLibrary& library, QWidget* parent, std::function<void(const QString&)> status);

    void askChange(Controller* controller, const QString& instanceId);
    void askOutdated(Controller* controller, const QStringList& instanceIds);

private:
    TemplateLibrary& library_;
    QWidget* parent_;
    std::function<void(const QString&)> status_;
};
