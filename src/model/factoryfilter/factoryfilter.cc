// factoryfilter.cc – see factoryfilter.h.
// SPDX-License-Identifier: MIT
#include "model/factoryfilter/factoryfilter.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/everyday/everyday.h"
#include "search/search.h"

namespace gps::model {
namespace {

std::string Lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool Has(const std::string& haystack, std::string_view word) {
  return haystack.find(word) != std::string::npos;
}

bool RoleFits(RoleChoice role, const FactoryEntry& f) {
  switch (role) {
    case RoleChoice::kAny:
      return true;
    case RoleChoice::kSource:
      return f.is_source;
    case RoleChoice::kSink:
      return f.is_sink;
    case RoleChoice::kFilter:
      return !f.is_source && !f.is_sink;
  }
  return true;
}

bool PadsFit(PadsChoice pads, const FactoryEntry& f) {
  switch (pads) {
    case PadsChoice::kAny:
      return true;
    case PadsChoice::kAlways:  // no pad of the other kinds counts as always
      return f.has_always_src || f.has_always_sink ||
             !(f.has_sometimes_src || f.has_sometimes_sink ||
               f.has_request_src || f.has_request_sink);
    case PadsChoice::kSometimes:
      return f.has_sometimes_src || f.has_sometimes_sink;
    case PadsChoice::kRequest:
      return f.has_request_src || f.has_request_sink;
  }
  return true;
}

bool DomainFits(DomainChoice domain, const FactoryEntry& f) {
  const std::string klass = Lower(f.klass);
  switch (domain) {
    case DomainChoice::kAny:
      return true;
    case DomainChoice::kVideo:
      return Has(klass, "video") || Has(klass, "image");
    case DomainChoice::kAudio:
      return Has(klass, "audio");
    case DomainChoice::kNetwork:
      return Has(klass, "network") || Has(klass, "rtp");
    case DomainChoice::kDeepStream:
      return f.nvidia;
  }
  return true;
}

template <typename Value>
std::optional<Value> Named(const std::vector<Choice<Value>>& choices,
                           std::string_view word) {
  const std::string want = Lower(word);
  for (const Choice<Value>& c : choices) {
    if (c.word == want) return c.value;
  }
  return std::nullopt;
}

}  // namespace

bool FactoryFilter::Any() const {
  return !text.empty() || role != RoleChoice::kAny ||
         pads != PadsChoice::kAny || domain != DomainChoice::kAny;
}

std::vector<FactoryEntry> Filtered(const FactoryFilter& filter,
                                   const std::vector<FactoryEntry>& factories) {
  const search::Typed typed(filter.text);
  std::map<std::string, int> ranks;
  std::vector<std::string> names;
  std::map<std::string, const FactoryEntry*> fit;
  for (const FactoryEntry& f : factories) {
    if (!RoleFits(filter.role, f) || !PadsFit(filter.pads, f) ||
        !DomainFits(filter.domain, f)) {
      continue;
    }
    const Everyday* e = EverydayOf(f.factory);
    const std::string words =
        e ? std::string(e->words) + " " + std::string(e->search) : "";
    const auto rank = typed.Rank(
        {f.factory, words, f.long_name + " " + f.klass, e != nullptr});
    if (!rank) continue;
    names.push_back(f.factory);
    ranks[f.factory] = *rank;
    fit[f.factory] = &f;
  }
  if (!typed.empty()) {
    EverydayFirst(names);
    std::ranges::stable_sort(names, {}, [&ranks](const std::string& name) {
      return ranks.at(name);
    });
  }
  std::vector<FactoryEntry> out;
  out.reserve(names.size());
  for (const std::string& name : names) out.push_back(*fit.at(name));
  return out;
}

std::vector<Choice<RoleChoice>> RoleChoices() {
  return {
      {RoleChoice::kAny, "any", "Any role", "Every element"},
      {RoleChoice::kSource, "source", "Sources",
       "Elements that make data: cameras, files, test patterns"},
      {RoleChoice::kFilter, "filter", "Filters",
       "Elements with inputs and outputs: they change what passes"},
      {RoleChoice::kSink, "sink", "Sinks",
       "Elements that take data out: screens, files, the network"},
  };
}

std::vector<Choice<PadsChoice>> PadsChoices() {
  return {
      {PadsChoice::kAny, "any", "Any pads", "Every element"},
      {PadsChoice::kAlways, "always", "Always",
       "Pads that are always there: link them as they are"},
      {PadsChoice::kSometimes, "sometimes", "Sometimes",
       "Pads that appear while running, as a demuxer finds streams"},
      {PadsChoice::kRequest, "request", "Request",
       "Pads made on request, as many as linked: muxers, tees, mixers"},
  };
}

std::vector<Choice<DomainChoice>> DomainChoices() {
  return {
      {DomainChoice::kAny, "any", "Any domain", "Every element"},
      {DomainChoice::kVideo, "video", "Video", "Video and image elements"},
      {DomainChoice::kAudio, "audio", "Audio", "Audio elements"},
      {DomainChoice::kNetwork, "network", "Network",
       "Network and RTP elements: RTSP, UDP, TCP, HTTP"},
      {DomainChoice::kDeepStream, "deepstream", "DeepStream",
       "NVIDIA's DeepStream and GPU elements"},
  };
}

std::optional<RoleChoice> RoleNamed(std::string_view word) {
  return Named(RoleChoices(), word);
}
std::optional<PadsChoice> PadsNamed(std::string_view word) {
  return Named(PadsChoices(), word);
}
std::optional<DomainChoice> DomainNamed(std::string_view word) {
  return Named(DomainChoices(), word);
}

}  // namespace gps::model
