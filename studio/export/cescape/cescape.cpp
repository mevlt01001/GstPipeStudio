// cescape.cpp – see cescape.h.
#include "cescape.h"


namespace moduleexport {

QString cEscape(const std::string& text) {
    QString out;
    out.reserve(static_cast<int>(text.size()) + 8);
    out += '"';
    for (unsigned char c : text) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20 || c == 0x7f) {
                out += QString("\\x%1").arg(c, 2, 16, QLatin1Char('0'));
            } else {
                out += QChar(c);
            }
            break;
        }
    }
    out += '"';
    return out;
}

QString cEscape(const QString& text) { return cEscape(text.toStdString()); }

}  // namespace moduleexport
