// workspace.h – what the file flows (FileOperations, SaveFlow, PluginStudio) may ask of the window: the open tabs
// and their files, opening something in a tab, a parent for their dialogs, and telling the user. MainWindow
// implements both; the flows depend on these, never on the window, so the window can own them without a cycle.
#pragma once

#include <QString>

#include "componentprovider.h"
#include "diagnosticlog.h"
#include "notice.h"

class Document;
class DocumentRegistry;
class DocumentTabs;
class QWidget;

class Workspace {
public:
    virtual ~Workspace() = default;
    virtual DocumentTabs* documentTabs() const = 0;
    virtual DocumentRegistry* registry() const = 0;  // the open tabs' files, watched on disk
    virtual void openFile(const QString& path) = 0;
    virtual Document* openComponent(const ComponentRef& component) = 0;
    virtual QWidget* dialogParent() = 0;  // what their dialogs and menus open over
};

class Notifier {
public:
    virtual ~Notifier() = default;
    virtual void notify(const Notice& notice) = 0;
    virtual void appendDiagnostic(LogChannel channel, const QString& source, const QString& message,
                                  NoticeSeverity severity = NoticeSeverity::Info) = 0;
};
