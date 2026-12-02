// cescape.h – text written into generated C++ as a string literal.
#pragma once

#include <QString>
#include <string>

namespace moduleexport {

// text as a C string literal, quotes included, every special character escaped
QString cEscape(const std::string& text);
QString cEscape(const QString& text);

}  // namespace moduleexport
