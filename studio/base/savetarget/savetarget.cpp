// savetarget.cpp – see savetarget.h.
#include "savetarget.h"

#include <QDir>
#include <QFileInfo>

#include "apppaths.h"

QStringList SaveTarget::templateFolders() const { return {AppPaths::templates()}; }

int UntitledTarget::lowestFree(const QList<const SaveTarget*>& open) {
    QList<int> taken;
    for (const SaveTarget* t : open) {
        if (auto* untitled = dynamic_cast<const UntitledTarget*>(t)) taken << untitled->number_;
    }
    int n = 1;
    while (taken.contains(n)) ++n;
    return n;
}
