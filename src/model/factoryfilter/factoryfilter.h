// factoryfilter.h – which factories a typed text and three choices leave.
// Secret: what makes a factory a source, a filter or a sink, which of its pads
// a choice asks for, which domain it is of (its class's words; DeepStream:
// NVIDIA's own), what a typed text looks through (its name, the plain words
// model.everyday has for it, its long name, its class), and the words a command
// line and a menu use for each choice.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_FACTORYFILTER_FACTORYFILTER_H_
#define GPS_MODEL_FACTORYFILTER_FACTORYFILTER_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"

namespace gps::model {

enum class RoleChoice { kAny, kSource, kFilter, kSink };
enum class PadsChoice { kAny, kAlways, kSometimes, kRequest };
enum class DomainChoice { kAny, kVideo, kAudio, kNetwork, kDeepStream };

struct FactoryFilter {
  std::string text;
  RoleChoice role = RoleChoice::kAny;
  PadsChoice pads = PadsChoice::kAny;
  DomainChoice domain = DomainChoice::kAny;
  bool Any() const;  // narrows at all
  bool operator==(const FactoryFilter&) const = default;
};

// With a text the best first (search), else in their order.
std::vector<FactoryEntry> Filtered(const FactoryFilter& filter,
                                   const std::vector<FactoryEntry>& factories);

// A choice as a command line writes it ("source") and as a menu shows it
// ("Sources"), kAny first; word() of kAny is "any".
template <typename Value>
struct Choice {
  Value value;
  std::string_view word;
  std::string_view label;
  std::string_view what;  // a hover's sentence
};
std::vector<Choice<RoleChoice>> RoleChoices();
std::vector<Choice<PadsChoice>> PadsChoices();
std::vector<Choice<DomainChoice>> DomainChoices();
std::optional<RoleChoice> RoleNamed(std::string_view word);
std::optional<PadsChoice> PadsNamed(std::string_view word);
std::optional<DomainChoice> DomainNamed(std::string_view word);

}  // namespace gps::model

#endif  // GPS_MODEL_FACTORYFILTER_FACTORYFILTER_H_
