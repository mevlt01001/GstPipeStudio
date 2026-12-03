// pads.cpp – see pads.h.
#include "pads.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace gps {

std::string padIdentity(const std::string& templateName, int index) {
    return templateName + "#" + std::to_string(index);
}

bool splitPadIdentity(const std::string& identity, std::string* templateName, int* index) {
    size_t hash = identity.rfind('#');
    if (hash == std::string::npos || hash == 0 || hash + 1 >= identity.size() || identity.size() - hash > 9) return false;
    for (size_t i = hash + 1; i < identity.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(identity[i]))) return false;
    }
    if (templateName) *templateName = identity.substr(0, hash);
    if (index) *index = std::stoi(identity.substr(hash + 1));
    return true;
}

Pad::Presence presenceOf(const std::string& text) {
    return text == "always" ? Pad::Presence::Always : text == "request" ? Pad::Presence::Request : Pad::Presence::Sometimes;
}

bool isTemplateName(const std::string& padName) {
    return padName.find('%') != std::string::npos;
}

std::map<std::string, int> defaultRequestSrc(const std::vector<std::pair<std::string, std::string>>& srcTemplates) {
    std::map<std::string, int> counts;
    if (srcTemplates.empty()) return counts;
    bool allRequest = std::all_of(srcTemplates.begin(), srcTemplates.end(),
                                  [](const auto& t) { return t.second == "request"; });
    if (allRequest) counts[srcTemplates.front().first] = 1;
    return counts;
}

// ---- addresses

std::string PadRef::templateName() const {
    std::string name;
    return splitPadIdentity(identity, &name, nullptr) ? name : identity;
}

std::string PadRef::linkName() const { return isSrc() ? identity : templateName(); }

std::string PadRef::key() const { return element + "|" + identity + (isSrc() ? "|src" : "|sink"); }

std::optional<PadRef> PadRef::fromKey(const std::string& key) {
    const size_t first = key.find('|'), last = key.rfind('|');
    if (first == std::string::npos || first == last || first == 0 || last == first + 1) return std::nullopt;
    const std::string side = key.substr(last + 1);
    if (side != "src" && side != "sink") return std::nullopt;
    return PadRef{key.substr(0, first), key.substr(first + 1, last - first - 1),
                  side == "src" ? Pad::Direction::Source : Pad::Direction::Sink};
}

bool PadRef::operator==(const PadRef& o) const { return element == o.element && identity == o.identity && direction == o.direction; }

bool PadRef::operator<(const PadRef& o) const {
    return std::tie(element, identity, direction) < std::tie(o.element, o.identity, o.direction);
}

std::string LinkRef::id() const { return src.element + "|" + src.identity; }

}  // namespace gps
