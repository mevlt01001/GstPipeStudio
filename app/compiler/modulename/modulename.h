// modulename.h – the name an exported module goes by: what makes a valid one, and a valid one made from a title.
#pragma once

#include <QString>

namespace ModuleName {

QString validate(const QString& name);  // why it cannot be one, "" when it can
QString sanitize(const QString& name);  // a valid name made from any text

}  // namespace ModuleName
