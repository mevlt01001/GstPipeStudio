// exploreroperations.h – what the Explorer asks to be done with a row: open it, its menu, rename (with the reason a
// name is refused), delete, and any other action of its menu. FileOperations carries them out; the Explorer knows
// only this, so it sits below the window and the file flows.
#pragma once

#include <QList>
#include <QPoint>
#include <QString>
#include <functional>

#include "explorerentry.h"
#include "explorersource.h"

class ExplorerOperations {
public:
    virtual ~ExplorerOperations() = default;
    // The menu of an entry. own carries out the actions its caller does itself (the Explorer renames in place and
    // refreshes its sections): true when it did.
    using Own = std::function<bool(ExplorerAction)>;
    virtual void run(ExplorerAction action, const ExplorerEntry& entry) = 0;
    virtual void open(const ExplorerEntry& entry) = 0;
    virtual void popup(const QList<ExplorerAction>& actions, const ExplorerEntry& entry, const QPoint& at, const Own& own) = 0;
    virtual QString nameError(const ExplorerEntry& entry, const QString& wanted) const = 0;  // "" when it can be called so
    virtual bool rename(const ExplorerEntry& entry, const QString& wanted) = 0;
    virtual bool remove(const ExplorerEntry& entry) = 0;  // asks first; to the trash
};
