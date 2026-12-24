// remedy.h – the one edit that gets rid of a trouble, for a button.
// Secret: which edit a check's diagnostic or a run's explanation stands for,
// how it is said in a few words, and when the document has no place for it.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_REMEDY_REMEDY_H_
#define GPS_DOC_REMEDY_REMEDY_H_

#include <optional>
#include <string>
#include <variant>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

struct PutBehind {  // a new element, in the link of this src pad
  std::string factory;
  model::SrcPadKey pad;
  bool before_caps = false;  // see Editor::AddAfter
  bool operator==(const PutBehind&) const = default;
};
struct SetTo {
  std::string element, property, value;
  bool operator==(const SetTo&) const = default;
};
using Remedy = std::variant<PutBehind, SetTo>;

// nullopt: no single edit is known to help.
std::optional<Remedy> RemedyOf(const engine::Diagnostic& diagnostic);
std::optional<Remedy> RemedyOf(const engine::Explanation& explanation);

// "Put videoconvert behind scale", "Set sync to false".
std::string WordOf(const Remedy& remedy);
// The same beside a sentence that has just named the place: "Put videoconvert
// there".
std::string WordThere(const Remedy& remedy);

// Whether it is about the document's own elements: one inside a template's
// copy is changed in the template.
bool Fits(const Remedy& remedy, const model::Graph& graph);
Why Do(Editor& editor, const Remedy& remedy);

}  // namespace gps::doc

#endif  // GPS_DOC_REMEDY_REMEDY_H_
