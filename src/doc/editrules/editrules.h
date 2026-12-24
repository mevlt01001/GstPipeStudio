// editrules.h – edits a document.
// Secret: what an edit may do and what it takes along: which pad a link goes
// to, what goes when an element goes. A refused edit says why and leaves the
// document as it was. Whether a property's value fits is not asked here;
// validation tells.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_EDITRULES_EDITRULES_H_
#define GPS_DOC_EDITRULES_EDITRULES_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

using Why = std::optional<std::string>;  // why not; nullopt: it was done
using Values = std::map<std::string, std::string>;

// The two ends of a link, as a person names them. A pad is an Always pad's
// name, a template ("src_%u", the first free one of it), a numbered one of it
// ("src_%u#1"), or "": the only one the element can offer that fits the other
// end.
struct Ends {
  std::string src, src_pad, sink, sink_pad;
};

// The pads of a template's content a link to a reference of it may name, as
// "<member>.<pad>": those without a link inside. A Request src pad is none: its
// element would have to ask for it, and that is in the template.
std::vector<model::PadTemplateInfo> OpenPads(const model::Graph& content,
                                             engine::Catalog& catalog);

// The boxes and the links between them, as a document of its own: what is
// copied. A pad that was asked for and is linked to nothing now is gone.
model::Graph PartOf(const model::Graph& graph,
                    const std::set<std::string>& boxes);

class Editor {
 public:
  // templates: what the document may refer to; without it what is inside a
  // reference is taken as written.
  Editor(model::Graph& graph, engine::Catalog& catalog,
         TemplateSource templates = {})
      : graph_(graph), catalog_(catalog), templates_(std::move(templates)) {}

  struct Added {
    std::vector<std::string> names;
  };
  std::variant<Added, std::string> Add(const std::string& factory,
                                       const Values& properties);
  // A new one behind an element's src pad, linked. Behind a pad that is linked
  // it goes in between: the caps stay on the link into it (before_caps: they go
  // on the one out of it, which gives what they ask for), the sink pad's
  // properties on the one out of it. pad "": a free one, or the only linked
  // one.
  std::variant<Added, std::string> AddAfter(const std::string& factory,
                                            const Values& properties,
                                            const std::string& element,
                                            const std::string& pad,
                                            bool before_caps = false);
  std::variant<Added, std::string> AddTemplate(
      const std::string& name, const Values& parameters);  // a reference to it
  // Others with the same properties, or parameters, and the links between them;
  // not linked to the rest.
  std::variant<Added, std::string> Duplicate(
      const std::set<std::string>& boxes);
  // Another document's elements and references, under new names, and its links:
  // imported, pasted. Refused when one of its templates is not found here.
  std::variant<Added, std::string> Append(const model::Graph& other);
  // Its links, run-time parameters and traces in template copies go too. heal:
  // what it stood between is linked.
  Why Remove(const std::string& element, bool heal);
  // nullopt: the default. Of a reference: its template's parameters.
  Why SetProperties(
      const std::string& element,
      const std::map<std::string, std::optional<std::string>>& values);
  Why Connect(
      const Ends& ends, const std::string& caps,
      const Values& sink_pad_props = {});  // of the sink pad: compositor's xpos
  // By the src pad of the link; "" the element's only linked one. A Request pad
  // goes with its link, and the later ones of its template move down: a pad
  // left without a link would keep the pipeline from running.
  Why Disconnect(const std::string& element, const std::string& pad);
  Why SetCaps(const std::string& element, const std::string& pad,
              const std::string& caps);
  Why SetSinkPadProperties(
      const std::string& element, const std::string& pad,
      const std::map<std::string, std::optional<std::string>>& values);
  // A known name: elsewhere now. Of a reference: "<member>.<property>", or one
  // of its template's parameters.
  Why Expose(const std::string& name, const std::string& element,
             const std::string& property);
  Why Unexpose(const std::string& name);  // the property keeps its value

 private:
  struct SrcEnd {
    model::SrcPadKey key;
    bool request = false;  // asked for, not found
  };
  using Pads = std::vector<model::PadTemplateInfo>;
  struct Node;
  std::optional<Node> NodeOf(const std::string& name) const;
  Why SinkPadProblem(const model::SinkPadKey& pad,
                     const std::string& property) const;
  Pads PadsOf(const std::string& element, bool src, const std::string& pad)
      const;  // pad "": all; none when they are not known
  // others: what the link may go on to at its other end.
  std::variant<SrcEnd, std::string> FreeSrc(const std::string& element,
                                            const std::string& pad,
                                            const Pads& others);
  std::variant<model::SinkPadKey, std::string> FreeSink(
      const std::string& element, const std::string& pad, const Pads& others);

  Why PutBetween(const std::string& name, const model::SrcPadKey& behind,
                 bool before_caps);

  model::Graph& graph_;
  engine::Catalog& catalog_;
  TemplateSource templates_;
};

}  // namespace gps::doc

#endif  // GPS_DOC_EDITRULES_EDITRULES_H_
