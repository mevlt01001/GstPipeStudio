// planning.cpp – see planning.h.
#include "doc/planning/planning.h"

#include <algorithm>

namespace gps::doc {

std::variant<model::Plan, model::PlanError> planOf(const model::Graph& graph) {
    // A template copy that holds nothing in the document is a reference to a template file: step 2 opens those.
    // A copy whose members are in the document is only bookkeeping; its elements run as they are.
    for (const model::Graph::Template& t : graph.templates()) {
        const bool holds = std::any_of(graph.elements().begin(), graph.elements().end(), [&](const auto& e) { return e.group == t.id; }) ||
                           std::any_of(graph.templates().begin(), graph.templates().end(), [&](const auto& o) {
                               const std::string* parent = o.get("parent");
                               return parent && *parent == t.id;
                           });
        if (!holds && !t.get("parent")) return model::PlanError{"template " + *t.get("template") + ": template references arrive in step 2"};
    }

    model::Plan plan;
    for (const auto& e : graph.elements()) plan.elements.push_back({e.name, e.factory, e.props, e.requestSrc});
    for (const auto& l : graph.links()) plan.links.push_back({l.src, l.sink, l.caps, l.sinkPadProps});
    for (const auto& x : graph.exposed()) plan.params.push_back({x.name, x.element, x.property});
    if (auto error = model::check(plan)) return *error;
    return plan;
}

}  // namespace gps::doc
