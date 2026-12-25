// remedy.cc – see remedy.h.
// SPDX-License-Identifier: MIT
#include "doc/remedy/remedy.h"

#include <algorithm>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

std::optional<Remedy> RemedyOf(const engine::Diagnostic& diagnostic) {
  const auto pad = model::SrcFromText(diagnostic.element, diagnostic.pad);
  if (diagnostic.between.empty() || !pad) return std::nullopt;
  return PutBehind{diagnostic.between.front(), *pad, diagnostic.before_caps};
}

std::optional<Remedy> RemedyOf(const engine::Explanation& explanation) {
  if (const auto* queue =
          std::get_if<engine::QueueAfter>(&explanation.remedy)) {
    return PutBehind{"queue", queue->pad};
  }
  if (const auto* set = std::get_if<engine::SetProperty>(&explanation.remedy)) {
    return SetTo{set->element, set->property, set->value};
  }
  return std::nullopt;
}

std::optional<Remedy> Together(const std::optional<Remedy>& one,
                               const std::optional<Remedy>& other) {
  const auto* more = other ? std::get_if<PutBehind>(&*other) : nullptr;
  if (!one || more == nullptr) return one;
  PutEach all;
  if (const auto* put = std::get_if<PutBehind>(&*one)) {
    all = {put->factory, {put->pad}};
  } else if (const auto* each = std::get_if<PutEach>(&*one)) {
    all = *each;
  }
  if (all.factory != more->factory ||
      all.pads.front().element != more->pad.element ||
      std::ranges::find(all.pads, more->pad) != all.pads.end()) {
    return one;
  }
  all.pads.push_back(more->pad);
  return all;
}

std::vector<std::string> FactoriesOf(const Remedy& remedy) {
  if (const auto* put = std::get_if<PutBehind>(&remedy)) return {put->factory};
  if (const auto* each = std::get_if<PutEach>(&remedy)) return {each->factory};
  return {};
}

std::string WordOf(const Remedy& remedy) {
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return "Put a " + each->factory + " in each branch of " +
           each->pads.front().element;
  }
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    return "Put " + put->factory + " behind " + put->pad.element;
  }
  const auto& set = std::get<SetTo>(remedy);
  return "Set " + set.property + " to " + set.value;
}

std::string WordThere(const Remedy& remedy) {
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return "Put a " + each->factory + " in each";
  }
  const auto* put = std::get_if<PutBehind>(&remedy);
  return put != nullptr ? "Put " + put->factory + " there" : WordOf(remedy);
}

bool Fits(const Remedy& remedy, const model::Graph& graph) {
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    return std::ranges::any_of(graph.links(), [put](const auto& link) {
      return link.src == put->pad;
    });
  }
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return std::ranges::all_of(each->pads, [&](const model::SrcPadKey& pad) {
      return Fits(PutBehind{each->factory, pad}, graph);
    });
  }
  return graph.Find(std::get<SetTo>(remedy).element) != nullptr;
}

Why Do(Editor& editor, const Remedy& remedy) {
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    const auto added =
        editor.AddAfter(put->factory, {}, put->pad.element,
                        model::PadText(put->pad), put->before_caps);
    const auto* why = std::get_if<std::string>(&added);
    return why ? Why(*why) : std::nullopt;
  }
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    for (const model::SrcPadKey& pad : each->pads) {
      if (Why why = Do(editor, PutBehind{each->factory, pad})) return why;
    }
    return std::nullopt;
  }
  const auto& set = std::get<SetTo>(remedy);
  return editor.SetProperties(set.element, {{set.property, set.value}});
}

}  // namespace gps::doc
