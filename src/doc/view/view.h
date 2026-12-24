// view.h – what a document shows of itself: each box's pads, what a selected
// box or link shows, the factories it needs, and a reference's file.
// Secret: which of the catalog's answers a box shows (an element's pad
// templates, a reference's open pads); what a selection shows (an element's
// factory and values, a reference's template, parameters and values, a link's
// caps and its sink pad's properties); which factories a document asks the
// catalog for (those of the templates it refers to too); which file a
// reference's box opens. Any interface draws these; it asks the catalog that is
// kept (doc::Library).
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_VIEW_VIEW_H_
#define GPS_DOC_VIEW_VIEW_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "doc/diagram/diagram.h"
#include "doc/library/library.h"
#include "doc/session/session.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/kind/kind.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

using Values = std::map<std::string, std::string>;

struct ElementView {
  std::string name;
  model::Kind kind;
  model::FactoryInfo info;
  Values values;   // its properties set
  Values outside;  // property -> the document's parameter that sets it
};
// An element that is not installed here: what the file says of it.
struct UnknownView {
  std::string name;
  std::string factory;
  Values values;
};
struct ReferenceView {
  std::string id;
  std::string template_name;
  std::vector<std::string> parameters;  // its template's; none: not found
  Values values;                        // the parameters set
  Values outside;  // of them -> the document's parameter that sets it
};
struct LinkView {
  std::string title;  // "src → sink"
  std::string caps;
  std::vector<model::PropertyInfo> sink_pad;  // its sink pad's properties
  Values values;                              // those set
  std::string flowed;  // what the last validation saw in it; "": not known
};
// Nothing: what is selected is not there.
using Shown = std::variant<std::monostate, ElementView, UnknownView,
                           ReferenceView, LinkView>;

// The document's parameters: name -> "<box>.<property>".
Values ParametersOf(const Session& session);

Pads PadsOf(const Session& session, Library& library);
// own: the factories the user made.
using Own = std::set<std::string>;
// What each element is; of one whose factory is not known, nothing.
std::map<std::string, model::Kind> KindsOf(const Session& session,
                                           Library& library, const Own& own);
Shown BoxShows(const Session& session, Library& library, const std::string& box,
               const Own& own = {});
Shown LinkShows(const Session& session, Library& library,
                const model::SrcPadKey& link);
// The caps each link carried at the last validation, those it saw.
std::map<model::SrcPadKey, std::string> FlowsOf(const Session& session);
// The links whose two sides did not meet then.
std::set<model::SrcPadKey> RefusedOf(const Session& session);
// What a src pad gives, for Catalog::Compatible: what the last validation
// saw it could carry, or what its template says. "ANY": anything; none: there
// is no such pad.
std::optional<std::string> OfferOf(const Session& session, Library& library,
                                   const std::string& box,
                                   const std::string& pad);
// Of a graph's elements and of the templates its references open, once each.
std::vector<std::string> FactoriesOf(const Session& session,
                                     const model::Graph& graph);
// The template file of a reference's box; none for an element, or when its
// template is not found.
std::optional<std::string> TemplatePathOf(const Session& session,
                                          const std::string& box);

}  // namespace gps::doc

#endif  // GPS_DOC_VIEW_VIEW_H_
