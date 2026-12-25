// importing.cc – see importing.h.
// SPDX-License-Identifier: MIT
#include "doc/importing/importing.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {
namespace {

using model::Imported;
using model::Plan;

// Turns one capsfilter that does nothing but hold caps into the caps of the
// link out of it, whose place among the links says which pad of a mixer it goes
// to; false when none is left.
bool FoldCapsFilter(Imported& imported) {
  auto& [elements, links, params] = imported.plan;
  for (size_t i = 0; i < elements.size(); ++i) {
    const Plan::Element& e = elements[i];
    const auto caps = e.props.find("caps");
    if (e.factory != "capsfilter" || e.props.size() != 1 ||
        caps == e.props.end() || caps->second.empty()) {
      continue;
    }
    if (!e.request_src.empty() || imported.request_sink.count(e.name)) continue;
    std::vector<size_t> in, out;
    for (size_t l = 0; l < links.size(); ++l) {
      if (links[l].sink.element == e.name) in.push_back(l);
      if (links[l].src.element == e.name) out.push_back(l);
    }
    if (in.size() != 1 || out.size() != 1) continue;
    Plan::Link& kept = links[out[0]];
    const Plan::Link& gone = links[in[0]];
    if (!kept.caps.empty() || !gone.sink_pad_props.empty() ||
        !gone.caps.empty()) {
      continue;  // a link holds one caps
    }
    kept.caps = caps->second;
    kept.src = gone.src;
    links.erase(links.begin() + static_cast<std::int64_t>(in[0]));
    elements.erase(elements.begin() + static_cast<std::int64_t>(i));
    return true;
  }
  return false;
}

}  // namespace

Imported Folded(Imported imported) {
  while (FoldCapsFilter(imported)) {
  }
  return imported;
}

model::Graph GraphOf(const Imported& imported) {
  Imported folded = Folded(imported);
  model::Graph graph;
  model::Graph::Header header;
  header.name = folded.native_name;
  header.next = folded.next;
  graph.SetHeader(header);
  for (const Plan::Element& e : folded.plan.elements) {
    graph.Add(model::Graph::Element{e.name, e.factory, "", e.props,
                                    e.request_src,
                                    folded.request_sink[e.name]});
  }
  for (const Plan::Link& l : folded.plan.links) {
    graph.Add(model::Graph::Link{l.src, l.sink, l.caps, l.sink_pad_props});
  }
  return graph;
}

}  // namespace gps::doc
