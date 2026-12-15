// padkey.cc – see padkey.h.
// SPDX-License-Identifier: MIT
#include "model/padkey/padkey.h"

#include <cctype>

namespace gps::model {

bool SinkPadKey::isRequestTemplate() const { return isTemplateName(name); }

std::string padText(const SrcPadKey& key) {
  return key.ordinal < 0 ? key.templateName
                         : key.templateName + "#" + std::to_string(key.ordinal);
}

std::optional<SrcPadKey> srcFromText(const std::string& element,
                                     const std::string& text) {
  if (text.empty()) return std::nullopt;
  const size_t hash = text.rfind('#');
  // At most 8 digits after a '#' that is not the first character; anything else
  // is an Always pad's own name.
  bool numbered = hash != std::string::npos && hash > 0 &&
                  hash + 1 < text.size() && text.size() - hash <= 9;
  for (size_t i = hash + 1; numbered && i < text.size(); ++i)
    numbered = std::isdigit(static_cast<unsigned char>(text[i])) != 0;
  if (!numbered) return SrcPadKey{element, text, -1};
  return SrcPadKey{element, text.substr(0, hash),
                   std::stoi(text.substr(hash + 1))};
}

SrcPadKey srcKeyOf(const std::string& element, const std::string& padName,
                   const std::string& templateName, bool always, int ordinal) {
  return always ? SrcPadKey{element, padName, -1}
                : SrcPadKey{element, templateName, ordinal};
}

SinkPadKey sinkKeyOf(const std::string& element, const std::string& padName,
                     const std::string& templateName, PadPresence presence) {
  return {element, presence == PadPresence::Request ? templateName : padName};
}

std::string displayName(const SrcPadKey& key) {
  return key.element + "." + padText(key);
}

std::string displayName(const SinkPadKey& key) {
  return key.element + "." + key.name;
}

std::optional<std::pair<std::string, std::string>> splitMember(
    const std::string& text) {
  const size_t dot = text.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == text.size())
    return std::nullopt;
  return std::make_pair(text.substr(0, dot), text.substr(dot + 1));
}

std::string openName(const std::string& element, const std::string& padName) {
  return element + "_" + padName;
}

bool isTemplateName(const std::string& padName) {
  return padName.find('%') != std::string::npos;
}

bool fitsTemplate(const std::string& padName, const std::string& templateName) {
  const size_t slot = templateName.find('%');
  if (slot == std::string::npos || slot + 1 >= templateName.size())
    return padName == templateName;
  if (padName.compare(0, slot, templateName, 0, slot) != 0) return false;
  const bool number = templateName[slot + 1] != 's';
  const std::string rest = templateName.substr(slot + 2);
  for (size_t end = slot;
       end < padName.size();) {  // one character more in the slot each time
    if (number && !std::isdigit(static_cast<unsigned char>(padName[end])))
      return false;
    if (fitsTemplate(padName.substr(++end), rest)) return true;
  }
  return false;
}

std::string expandSlot(const std::string& templateName, unsigned number) {
  size_t slot = templateName.find("%u");
  if (slot == std::string::npos) slot = templateName.find("%d");
  if (slot == std::string::npos) return "";
  std::string out = templateName;
  out.replace(slot, 2, std::to_string(number));
  return out;
}

}  // namespace gps::model
