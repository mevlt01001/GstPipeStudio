// planning.cpp – see planning.h.
#include "doc/planning/planning.h"

#include <set>

#include "doc/conffile/conffile.h"
#include "doc/templates/templates.h"
#include "os/files/files.h"

namespace gps::doc {

std::variant<model::Plan, model::PlanError> planOf(const model::Graph& graph) {
    // A template copy that holds nothing in the document is a reference; doc.templates opens it before planning.
    // A copy whose members are in the document is only bookkeeping; its elements run as they are.
    for (const model::Graph::Template& t : graph.templates()) {
        if (graph.isReference(t)) return model::PlanError{"template " + *t.get("template") + ": the reference was not opened"};
    }

    model::Plan plan;
    for (const auto& e : graph.elements()) plan.elements.push_back({e.name, e.factory, e.props, e.requestSrc});
    for (const auto& l : graph.links()) plan.links.push_back({l.src, l.sink, l.caps, l.sinkPadProps});
    for (const auto& x : graph.exposed()) plan.params.push_back({x.name, x.element, x.property});
    if (auto error = model::check(plan)) return *error;
    return plan;
}

std::variant<model::Plan, std::string> planOfDocument(const model::Graph& graph, const std::string& folder,
                                                      const std::vector<std::string>& libraries) {
    auto opened = expand(graph, fileSource(folder, libraries));
    if (auto* why = std::get_if<std::string>(&opened)) return *why;
    auto planned = planOf(std::get<model::Graph>(opened));
    if (auto* e = std::get_if<model::PlanError>(&planned)) return e->message;
    return std::get<model::Plan>(std::move(planned));
}

std::variant<model::Plan, std::string> planOfConf(std::string_view confText, const std::string& folder,
                                                  const std::vector<std::string>& libraries) {
    auto read = readConf(confText);
    if (auto* e = std::get_if<ConfError>(&read)) return e->text();
    return planOfDocument(std::get<model::Graph>(read), folder, libraries);
}

std::variant<model::Plan, std::string> planOfFile(const std::string& path, const std::vector<std::string>& libraries) {
    const auto text = os::readFile(path);
    if (!text) return "cannot read " + path;
    return planOfConf(*text, os::folderOf(path), libraries);
}

model::Plan reached(const model::Plan& plan, const std::function<bool(const std::string& factory)>& isSource) {
    std::set<std::string> in;
    std::vector<std::string> todo;
    for (const auto& e : plan.elements) {
        if (isSource(e.factory) && in.insert(e.name).second) todo.push_back(e.name);
    }
    while (!todo.empty()) {
        const std::string from = todo.back();
        todo.pop_back();
        for (const auto& l : plan.links) {
            if (l.src.element == from && in.insert(l.sink.element).second) todo.push_back(l.sink.element);
        }
    }
    model::Plan out;
    for (const auto& e : plan.elements) if (in.count(e.name)) out.elements.push_back(e);
    for (const auto& l : plan.links) if (in.count(l.src.element)) out.links.push_back(l);  // its sink is in too
    for (const auto& p : plan.params) if (in.count(p.element)) out.params.push_back(p);
    return out;
}

}  // namespace gps::doc
