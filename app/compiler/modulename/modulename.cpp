// modulename.cpp – see modulename.h.
#include "modulename.h"

#include <QRegularExpression>

namespace ModuleName {

QString validate(const QString& name) {
    if (name.isEmpty()) return "Module name cannot be empty.";
    static const QRegularExpression pattern("^[a-z][a-z0-9_]*$");
    if (!pattern.match(name).hasMatch()) {
        return "Module name must start with a lowercase letter and contain only lowercase letters, digits, and underscores.";
    }
    return {};
}

QString sanitize(const QString& name) {
    QString out = name.toLower();
    out.replace(QRegularExpression("[^a-z0-9_]"), "_");
    out.replace(QRegularExpression("_+"), "_");
    while (out.startsWith('_')) out.remove(0, 1);
    while (out.endsWith('_')) out.chop(1);
    if (out.isEmpty() || !out[0].isLetter()) out.prepend("pipeline_");
    return out;
}

}  // namespace ModuleName
