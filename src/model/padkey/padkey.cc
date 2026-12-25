// padkey.cc – see padkey.h.
// SPDX-License-Identifier: MIT
#include "model/padkey/padkey.h"

#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

namespace gps::model {

bool SinkPadKey::IsRequestTemplate() const { return IsTemplateName(name); }

std::string PadText(const SrcPadKey& key) {
  return key.ordinal < 0
             ? key.template_name
             : key.template_name + "#" + std::to_string(key.ordinal);
}

std::optional<SrcPadKey> SrcFromText(const std::string& element,
                                     const std::string& text) {
  if (text.empty()) return std::nullopt;
  const size_t hash = text.rfind('#');
  // At most 8 digits after a '#' that is not the first character; anything else
  // is an Always pad's own name.
  bool numbered = hash != std::string::npos && hash > 0 &&
                  hash + 1 < text.size() && text.size() - hash <= 9;
  for (size_t i = hash + 1; numbered && i < text.size(); ++i) {
    numbered = std::isdigit(static_cast<unsigned char>(text[i])) != 0;
  }
  if (!numbered) return SrcPadKey{element, text, -1};
  return SrcPadKey{element, text.substr(0, hash),
                   std::stoi(text.substr(hash + 1))};
}

SrcPadKey SrcKeyOf(const std::string& element, const std::string& pad_name,
                   const std::string& template_name, bool always, int ordinal) {
  return always ? SrcPadKey{element, pad_name, -1}
                : SrcPadKey{element, template_name, ordinal};
}

SinkPadKey SinkKeyOf(const std::string& element, const std::string& pad_name,
                     const std::string& template_name, PadPresence presence) {
  return {element,
          presence == PadPresence::kRequest ? template_name : pad_name};
}

std::string DisplayName(const SrcPadKey& key) {
  return key.element + "." + PadText(key);
}

std::string DisplayName(const SinkPadKey& key) {
  return key.element + "." + key.name;
}

std::string SpokenName(const SrcPadKey& key) {
  const std::string numbered =
      key.ordinal < 0
          ? ""
          : ExpandSlot(key.template_name, static_cast<unsigned>(key.ordinal));
  return numbered.empty() ? DisplayName(key) : key.element + "." + numbered;
}

std::optional<std::pair<std::string, std::string>> SplitMember(
    const std::string& text) {
  const size_t dot = text.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == text.size()) {
    return std::nullopt;
  }
  return std::make_pair(text.substr(0, dot), text.substr(dot + 1));
}

std::string OpenName(const std::string& element, const std::string& pad_name) {
  return element + "_" + pad_name;
}

bool IsTemplateName(const std::string& pad_name) {
  return pad_name.find('%') != std::string::npos;
}

bool FitsTemplate(const std::string& pad_name,
                  const std::string& template_name) {
  const size_t slot = template_name.find('%');
  if (slot == std::string::npos) return pad_name == template_name;
  // "%u", "%08x": behind the width is what stands there.
  const size_t letter = template_name.find_first_not_of("0123456789", slot + 1);
  if (letter == std::string::npos) return pad_name == template_name;
  if (pad_name.compare(0, slot, template_name, 0, slot) != 0) return false;
  const char what = template_name[letter];
  const std::string rest = template_name.substr(letter + 1);
  for (size_t end = slot;
       end < pad_name.size();) {  // one character more in the slot each time
    const auto one = static_cast<unsigned char>(pad_name[end]);
    if (what == 'x' ? !std::isxdigit(one) : what != 's' && !std::isdigit(one)) {
      return false;
    }
    if (FitsTemplate(pad_name.substr(++end), rest)) return true;
  }
  return false;
}

std::string ExpandSlot(const std::string& template_name, unsigned number) {
  size_t slot = template_name.find("%u");
  if (slot == std::string::npos) slot = template_name.find("%d");
  if (slot == std::string::npos) return "";
  std::string out = template_name;
  out.replace(slot, 2, std::to_string(number));
  return out;
}

std::string SinkNames::Next(const SinkPadKey& key) {
  const std::string numbered = ExpandSlot(key.name, given_[key]++);
  return numbered.empty() ? key.name : numbered;
}

}  // namespace gps::model
