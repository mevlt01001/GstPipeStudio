// editrules.h – edits a document.
// Secret (C24): what an edit may do and what it takes along: which pad a link goes to, what goes when an element goes.
// A refused edit says why and leaves the document as it was. Whether a property's value fits is not asked here;
// validation tells.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

using Why = std::optional<std::string>;  // why not; nullopt: it was done
using Values = std::map<std::string, std::string>;

// The two ends of a link, as a person names them. A pad is an Always pad's name, a template ("src_%u", the first free
// one of it), a numbered one of it ("src_%u#1"), or "": the only one the
// element can offer that fits the other end.
struct Ends {
    std::string src, srcPad, sink, sinkPad;
};

class Editor {
public:
    Editor(model::Graph& graph, engine::Catalog& catalog) : graph_(graph), catalog_(catalog) {}

    struct Added {
        std::vector<std::string> names;
    };
    std::variant<Added, std::string> add(const std::string& factory, const Values& properties);
    Added append(const model::Graph& other);  // an imported document's elements, under new names, and its links
    // Its links, run-time parameters and traces in template copies go too. heal: what it stood between is linked.
    Why remove(const std::string& element, bool heal);
    Why setProperties(const std::string& element, const std::map<std::string, std::optional<std::string>>& values);  // nullopt: the default
    Why connect(const Ends& ends, const std::string& caps);
    // By the src pad of the link; "" the element's only linked one. A Request pad goes with its link, and the later ones
    // of its template move down: a pad left without a link would keep the pipeline from running.
    Why disconnect(const std::string& element, const std::string& pad);
    Why setCaps(const std::string& element, const std::string& pad, const std::string& caps);
    Why expose(const std::string& name, const std::string& element, const std::string& property);  // a known name: elsewhere now

private:
    struct SrcEnd {
        model::SrcPadKey key;
        bool request = false;  // asked for, not found
    };
    using Pads = std::vector<model::PadTemplateInfo>;
    Pads padsOf(const std::string& element, bool src, const std::string& pad) const;  // pad "": all; none when they are not known
    // others: what the link may go on to at its other end.
    std::variant<SrcEnd, std::string> freeSrc(const std::string& element, const std::string& pad, const Pads& others);
    std::variant<model::SinkPadKey, std::string> freeSink(const std::string& element, const std::string& pad, const Pads& others);

    model::Graph& graph_;
    engine::Catalog& catalog_;
};

}  // namespace gps::doc
