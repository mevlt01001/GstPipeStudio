// plan.cpp – the rules of SPEC 4. Nothing in here knows an element by name except the queue (SPEC 4.4).
#include "graph.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>
#include <unordered_map>
#include <set>
#include <sstream>
#include <tuple>

namespace gps {

std::string padIdentity(const std::string& templateName, int index) {
    return templateName + "#" + std::to_string(index);
}

bool splitPadIdentity(const std::string& identity, std::string* templateName, int* index) {
    size_t hash = identity.rfind('#');
    if (hash == std::string::npos || hash == 0 || hash + 1 >= identity.size() || identity.size() - hash > 9) return false;
    for (size_t i = hash + 1; i < identity.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(identity[i]))) return false;
    }
    if (templateName) *templateName = identity.substr(0, hash);
    if (index) *index = std::stoi(identity.substr(hash + 1));
    return true;
}

Pad::Presence presenceOf(const std::string& text) {
    return text == "always" ? Pad::Presence::Always : text == "request" ? Pad::Presence::Request : Pad::Presence::Sometimes;
}

bool isTemplateName(const std::string& padName) {
    return padName.find('%') != std::string::npos;
}

std::map<std::string, int> defaultRequestSrc(const std::vector<std::pair<std::string, std::string>>& srcTemplates) {
    std::map<std::string, int> counts;
    if (srcTemplates.empty()) return counts;
    bool allRequest = std::all_of(srcTemplates.begin(), srcTemplates.end(),
                                  [](const auto& t) { return t.second == "request"; });
    if (allRequest) counts[srcTemplates.front().first] = 1;
    return counts;
}

// ---- addresses

std::string PadRef::templateName() const {
    std::string name;
    return splitPadIdentity(identity, &name, nullptr) ? name : identity;
}

std::string PadRef::linkName() const { return isSrc() ? identity : templateName(); }

std::string PadRef::key() const { return element + "|" + identity + (isSrc() ? "|src" : "|sink"); }

std::optional<PadRef> PadRef::fromKey(const std::string& key) {
    const size_t first = key.find('|'), last = key.rfind('|');
    if (first == std::string::npos || first == last || first == 0 || last == first + 1) return std::nullopt;
    const std::string side = key.substr(last + 1);
    if (side != "src" && side != "sink") return std::nullopt;
    return PadRef{key.substr(0, first), key.substr(first + 1, last - first - 1),
                  side == "src" ? Pad::Direction::Source : Pad::Direction::Sink};
}

bool PadRef::operator==(const PadRef& o) const { return element == o.element && identity == o.identity && direction == o.direction; }

bool PadRef::operator<(const PadRef& o) const {
    return std::tie(element, identity, direction) < std::tie(o.element, o.identity, o.direction);
}

std::string LinkRef::id() const { return src.element + "|" + src.identity; }

// ---- lookup

const Element* Graph::find(const std::string& name) const {
    for (const Element& e : elements) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

Element* Graph::find(const std::string& name) {
    return const_cast<Element*>(static_cast<const Graph*>(this)->find(name));
}

const TemplateInstance* Graph::instance(const std::string& id) const {
    for (const TemplateInstance& t : instances) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

TemplateInstance* Graph::instance(const std::string& id) {
    return const_cast<TemplateInstance*>(static_cast<const Graph*>(this)->instance(id));
}

std::string Graph::sinkIdentity(size_t index) const {
    const auto& link = links.at(index);
    if (!isTemplateName(link.sinkPad)) return link.sinkPad;
    int ordinal = 0;
    for (size_t i = 0; i < index; ++i)
        if (links[i].sinkElement == link.sinkElement && links[i].sinkPad == link.sinkPad) ++ordinal;
    return padIdentity(link.sinkPad, ordinal);
}

std::vector<std::string> Graph::elementNames() const {
    std::vector<std::string> out;
    for (const Element& e : elements) out.push_back(e.name);
    return out;
}

std::vector<std::string> Graph::factories() const {
    std::vector<std::string> out;
    for (const Element& e : elements) {
        if (std::find(out.begin(), out.end(), e.factory) == out.end()) out.push_back(e.factory);
    }
    return out;
}

std::map<std::string, int> Graph::linkedRequestPads(const std::string& element, Pad::Direction direction) const {
    std::map<std::string, int> out;
    for (const Connection& l : links) {
        std::string templateName;
        int k = 0;
        if (direction == Pad::Direction::Source) {
            if (l.srcElement == element && splitPadIdentity(l.srcPad, &templateName, &k)) ++out[templateName];
        } else if (l.sinkElement == element) {
            ++out[l.sinkPad];
        }
    }
    return out;
}

std::pair<double, double> Graph::topLeft() const {
    if (elements.empty()) return {0, 0};
    std::pair<double, double> corner{elements.front().x, elements.front().y};
    for (const Element& e : elements) corner = {std::min(corner.first, e.x), std::min(corner.second, e.y)};
    return corner;
}

PadRef Graph::srcOf(size_t link) const { return {links.at(link).srcElement, links.at(link).srcPad, Pad::Direction::Source}; }

PadRef Graph::sinkOf(size_t link) const { return {links.at(link).sinkElement, sinkIdentity(link), Pad::Direction::Sink}; }

int Graph::linkFrom(const std::string& srcElement, const std::string& srcPad) const {
    for (size_t i = 0; i < links.size(); ++i) {
        if (links[i].srcElement == srcElement && links[i].srcPad == srcPad) return static_cast<int>(i);
    }
    return -1;
}

int Graph::linkInto(const std::string& sinkElement, const std::string& sinkIdentity) const {
    for (size_t i = 0; i < links.size(); ++i) {
        if (links[i].sinkElement == sinkElement && this->sinkIdentity(i) == sinkIdentity) return static_cast<int>(i);
    }
    return -1;
}

std::vector<int> Graph::linksFromElement(const std::string& srcElement) const {
    std::vector<int> found;
    for (size_t i = 0; i < links.size(); ++i) {
        if (links[i].srcElement == srcElement) found.push_back(static_cast<int>(i));
    }
    return found;
}

std::vector<int> Graph::linksInto(const std::string& sinkElement) const {
    std::vector<int> found;
    for (size_t i = 0; i < links.size(); ++i) {
        if (links[i].sinkElement == sinkElement) found.push_back(static_cast<int>(i));
    }
    return found;
}

bool Graph::sinkPadTaken(const std::string& sinkElement, const std::string& sinkPad) const {
    return std::any_of(links.begin(), links.end(), [&](const Connection& l) {
        return l.sinkElement == sinkElement && l.sinkPad == sinkPad;
    });
}

bool Graph::validate(std::string* error) const {
    auto reject = [error](const std::string& reason) {
        if (error) *error = reason;
        return false;
    };
    std::unordered_map<std::string_view, size_t> nodes;
    nodes.reserve(elements.size());
    for (size_t i = 0; i < elements.size(); ++i) {
        const Element& element = elements[i];
        if (element.name.empty() || element.factory.empty() || !nodes.emplace(element.name, i).second)
            return reject("Elements need unique non-empty identities and factories");
        if (!std::isfinite(element.x) || !std::isfinite(element.y)) return reject("Element coordinates must be finite");
        for (const auto* pads : {&element.requestSrc, &element.requestSink})
            for (const auto& entry : *pads)
                if (entry.second < 0) return reject("A request pad count cannot be negative");
    }

    std::vector<std::vector<size_t>> downstream(elements.size());
    std::vector<size_t> incoming(elements.size());
    std::set<std::pair<std::string_view, std::string_view>> sourcePads, sinkPads;
    for (const Connection& link : links) {
        const auto source = nodes.find(link.srcElement);
        const auto sink = nodes.find(link.sinkElement);
        if (source == nodes.end() || sink == nodes.end() || link.srcPad.empty() || link.sinkPad.empty())
            return reject("Link " + link.srcElement + " -> " + link.sinkElement + " names a missing element or empty pad");
        if (!sourcePads.emplace(link.srcElement, link.srcPad).second)
            return reject("Source pad " + link.srcElement + "." + link.srcPad + " has two links");
        if (!isTemplateName(link.sinkPad) && !sinkPads.emplace(link.sinkElement, link.sinkPad).second)
            return reject("Sink pad " + link.sinkElement + "." + link.sinkPad + " has two links");
        downstream[source->second].push_back(sink->second);
        ++incoming[sink->second];
    }

    // In an acyclic graph, removing nodes with no remaining inputs visits every node.
    std::vector<size_t> ready;
    ready.reserve(elements.size());
    for (size_t i = 0; i < incoming.size(); ++i)
        if (incoming[i] == 0) ready.push_back(i);
    for (size_t i = 0; i < ready.size(); ++i)
        for (const size_t sink : downstream[ready[i]])
            if (--incoming[sink] == 0) ready.push_back(sink);
    if (ready.size() != elements.size()) return reject("A connection would create a cycle");

    std::set<std::string_view> exposedNames;
    for (const ExposedParam& parameter : exposed)
        if (!nodes.count(parameter.element) || parameter.name.empty() || !exposedNames.insert(parameter.name).second)
            return reject("Exposed property " + parameter.name + " has a missing owner or duplicate name");

    std::set<std::string_view> instanceIds;
    for (const auto& instance : instances)
        if (instance.id.empty() || !instanceIds.insert(instance.id).second)
            return reject("Template instances need unique identities");
    for (const auto& instance : instances) {
        if (!instance.parent.empty() && !instanceIds.count(instance.parent)) return reject("A template instance names a missing parent");
        if (isInside(instance.id, instance.id)) return reject("A template instance cannot be inside itself");
        std::set<std::string_view> parameterNames;
        for (const auto& parameter : instance.params)
            if (!isInside(parameter.element, instance.id) || !parameterNames.insert(parameter.name).second)
                return reject("A template parameter has a missing owner or duplicate name");
    }
    for (const Element& element : elements)
        if (!element.group.empty() && !instanceIds.count(element.group))
            return reject("An element names a missing template instance");
    return true;
}

std::string Graph::groupOf(const std::string& elementOrInstance) const {
    if (const Element* e = find(elementOrInstance)) return e->group;
    const TemplateInstance* t = instance(elementOrInstance);
    return t ? t->parent : "";
}

bool Graph::isInside(const std::string& elementOrInstance, const std::string& instanceId) const {
    for (std::string up = groupOf(elementOrInstance); !up.empty(); up = groupOf(up)) {
        if (up == instanceId) return true;
    }
    return false;
}

bool Graph::wouldCycle(const std::string& srcElement, const std::string& sinkElement) const {
    if (srcElement == sinkElement) return true;
    // A cycle appears if the sink element already leads back to the src element.
    std::vector<std::string> todo = {sinkElement};
    std::set<std::string> seen;
    while (!todo.empty()) {
        std::string current = todo.back();
        todo.pop_back();
        if (!seen.insert(current).second) continue;
        for (const Connection& l : links) {
            if (l.srcElement != current) continue;
            if (l.sinkElement == srcElement) return true;
            todo.push_back(l.sinkElement);
        }
    }
    return false;
}

std::map<std::string, int> Graph::levels() const {
    std::map<std::string, int> level, waiting;  // waiting: links into an element not visited yet
    for (const Element& e : elements) level[e.name] = 0, waiting[e.name] = 0;
    for (const Connection& l : links) ++waiting[l.sinkElement];
    std::vector<std::string> ready;
    for (const Element& e : elements) {
        if (waiting[e.name] == 0) ready.push_back(e.name);
    }
    size_t visited = 0;
    while (!ready.empty()) {
        std::string current = ready.back();
        ready.pop_back();
        ++visited;
        for (const Connection& l : links) {
            if (l.srcElement != current) continue;
            level[l.sinkElement] = std::max(level[l.sinkElement], level[current] + 1);
            if (--waiting[l.sinkElement] == 0) ready.push_back(l.sinkElement);
        }
    }
    return visited == elements.size() ? level : std::map<std::string, int>();
}

std::string Graph::ouroborosMessage(const std::string& srcElement, const std::string& sinkElement) {
    if (srcElement == sinkElement) {
        return "Ouroboros!: You cannot link '" + srcElement + "' back into itself — an element cannot eat its own tail!";
    }
    return "Ouroboros!: Linking '" + srcElement + "' into '" + sinkElement + "' creates a closed loop — pipelines cannot eat their own tail!";
}

std::vector<std::string> Graph::trackedElements(const TraitsFn& traits) const {
    std::set<std::string> active;
    std::vector<std::string> queue;
    for (const Element& e : elements) {
        if (traits && traits(e.factory).isSource) {
            active.insert(e.name);
            queue.push_back(e.name);
        }
    }
    while (!queue.empty()) {
        std::string current = queue.back();
        queue.pop_back();
        for (const Connection& l : links) {
            if (l.srcElement == current && active.insert(l.sinkElement).second) {
                queue.push_back(l.sinkElement);
            }
        }
    }
    std::vector<std::string> ordered;
    for (const Element& e : elements) {
        if (active.count(e.name)) ordered.push_back(e.name);
    }
    return ordered;
}

bool Graph::isElementTracked(const std::string& name, const TraitsFn& traits) const {
    std::vector<std::string> tracked = trackedElements(traits);
    return std::find(tracked.begin(), tracked.end(), name) != tracked.end();
}

// What runs: the tracked elements as a fragment of the graph, under its name.
Graph Graph::trackedSubplan(const TraitsFn& traits) const {
    Graph sub = subgraph(trackedElements(traits));
    sub.name = name;
    return sub;
}

Graph Graph::subgraph(const std::vector<std::string>& names) const {
    Graph out;
    const std::set<std::string> selected(names.begin(), names.end());
    for (const auto& e : elements) if (selected.count(e.name)) out.elements.push_back(e);
    for (const auto& l : links)
        if (selected.count(l.srcElement) && selected.count(l.sinkElement)) out.links.push_back(l);
    for (const auto& p : exposed) if (selected.count(p.element)) out.exposed.push_back(p);
    // A template instance comes along when all of its elements are selected.
    for (const auto& t : instances) {
        bool any = false, all = true;
        for (const auto& e : elements) {
            if (!isInside(e.name, t.id)) continue;
            any = true;
            all = all && selected.count(e.name) > 0;
        }
        if (any && all) out.instances.push_back(t);
    }
    for (auto& t : out.instances)
        if (!out.instance(t.parent)) t.parent.clear();
    for (auto& e : out.elements)
        if (!out.instance(e.group)) e.group.clear();
    out.nextId = nextId;
    return out;
}

// ---- additions

std::string Graph::newName(const std::string& factory) {
    std::string base;
    for (char c : factory) base += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return base + "_" + std::to_string(nextId++);
}

std::string Graph::addElement(const std::string& factory, const Props& props, double x, double y) {
    return addSource(factory, props, x, y);
}

std::string Graph::addSource(const std::string& factory, const Props& props, double x, double y) {
    Element e;
    e.name = newName(factory);
    e.factory = factory;
    e.props = props;
    e.x = x;
    e.y = y;
    elements.push_back(e);
    return e.name;
}

std::string Graph::addAfter(const std::string& srcElement, const std::string& srcPad, const std::string& factory,
                           const std::string& sinkPad, const Props& props, double x, double y) {
    if (!find(srcElement) || linkFrom(srcElement, srcPad) >= 0) return "";

    Element e;
    e.name = newName(factory);
    e.factory = factory;
    e.props = props;
    e.x = x;
    e.y = y;
    Connection l;
    l.srcElement = srcElement;
    l.srcPad = srcPad;
    l.sinkElement = e.name;
    l.sinkPad = sinkPad;
    elements.push_back(e);
    links.push_back(l);
    return e.name;
}

bool Graph::linkExisting(const std::string& srcElement, const std::string& srcPad, const std::string& sinkElement,
                        const std::string& sinkPad, const std::string& caps, const Props& sinkPadProps) {
    if (!find(srcElement) || !find(sinkElement) || linkFrom(srcElement, srcPad) >= 0) return false;
    if (!isTemplateName(sinkPad) && sinkPadTaken(sinkElement, sinkPad)) return false;
    if (wouldCycle(srcElement, sinkElement)) return false;

    Connection l;
    l.srcElement = srcElement;
    l.srcPad = srcPad;
    l.sinkElement = sinkElement;
    l.sinkPad = sinkPad;
    l.caps = caps;
    l.sinkPadProps = sinkPadProps;
    links.push_back(l);
    return true;
}

// ---- edits

bool Graph::setProps(const std::string& element, const Props& props) {
    Element* e = find(element);
    if (!e) return false;
    e->props = props;
    return true;
}

bool Graph::setCaps(const std::string& srcElement, const std::string& srcPad, const std::string& caps) {
    int i = linkFrom(srcElement, srcPad);
    if (i < 0) return false;
    links[i].caps = caps;
    return true;
}

bool Graph::setSinkPadProps(const std::string& srcElement, const std::string& srcPad, const Props& props) {
    int i = linkFrom(srcElement, srcPad);
    if (i < 0) return false;
    links[i].sinkPadProps = props;
    return true;
}

bool Graph::setRequestSrc(const std::string& element, const std::string& templateName, int count) {
    Element* e = find(element);
    if (!e || count < 0) return false;

    if (count < linkedRequestPads(element, Pad::Direction::Source)[templateName]) return false;

    std::vector<std::pair<int, int>> linked;  // (pad index, link index)
    for (size_t i = 0; i < links.size(); ++i) {
        std::string t;
        int k = 0;
        if (links[i].srcElement == element && splitPadIdentity(links[i].srcPad, &t, &k) && t == templateName) {
            linked.emplace_back(k, static_cast<int>(i));
        }
    }

    std::sort(linked.begin(), linked.end());
    for (size_t j = 0; j < linked.size(); ++j) links[linked[j].second].srcPad = padIdentity(templateName, static_cast<int>(j));
    if (count == 0) {
        e->requestSrc.erase(templateName);
    } else {
        e->requestSrc[templateName] = count;
    }
    return true;
}

bool Graph::setRequestSink(const std::string& element, const std::string& templateName, int count) {
    Element* e = find(element);
    if (!e || count < 0) return false;
    if (count < linkedRequestPads(element, Pad::Direction::Sink)[templateName]) return false;
    if (count == 0) e->requestSink.erase(templateName);
    else e->requestSink[templateName] = count;
    return true;
}

void Graph::setExposed(const std::vector<ExposedParam>& params) {
    exposed.clear();
    for (const ExposedParam& p : params) {
        if (find(p.element) && !p.name.empty()) exposed.push_back(p);
    }
}

bool Graph::disconnectBetween(const std::set<std::string>& chosen) {
    size_t before = links.size();
    links.erase(std::remove_if(links.begin(), links.end(),
                               [&](const Connection& l) { return chosen.count(l.srcElement) && chosen.count(l.sinkElement); }),
                links.end());
    return links.size() != before;
}

bool Graph::disconnectLink(const std::string& srcElement, const std::string& srcPad) {
    int i = linkFrom(srcElement, srcPad);
    if (i < 0) return false;
    links.erase(links.begin() + i);
    return true;
}

bool Graph::deleteElements(const std::vector<std::string>& names, bool autoHeal, int exitTotalSrcPads) {
    std::set<std::string> group;
    for (const std::string& n : names) {
        if (find(n)) group.insert(n);
    }
    if (group.empty()) return false;

    std::vector<Connection> inLinks, outLinks;
    for (const Connection& l : links) {
        bool srcIn = group.count(l.srcElement) > 0;
        bool snkIn = group.count(l.sinkElement) > 0;
        if (!srcIn && snkIn) inLinks.push_back(l);
        else if (srcIn && !snkIn) outLinks.push_back(l);
    }

    // Auto-heal when the removed subgraph has unambiguously 1 external incoming link and 1 external outgoing link.
    bool canHeal = autoHeal && inLinks.size() == 1 && outLinks.size() == 1 && exitTotalSrcPads <= 1;
    Connection healed;
    if (canHeal) {
        healed = inLinks[0];
        healed.sinkElement = outLinks[0].sinkElement;
        healed.sinkPad = outLinks[0].sinkPad;
        healed.sinkPadProps = outLinks[0].sinkPadProps;
        if (healed.caps.empty()) healed.caps = outLinks[0].caps;
    }

    Removal removed;
    for (const std::string& n : names) {
        if (find(n)) dropElement(n, &removed);
    }

    if (canHeal && !wouldCycle(healed.srcElement, healed.sinkElement)) {
        if (isTemplateName(healed.sinkPad) || !sinkPadTaken(healed.sinkElement, healed.sinkPad)) {
            links.push_back(healed);
        }
    }
    return true;
}

bool Graph::deleteElement(const std::string& name, bool autoHeal, int totalSrcPads) {
    return deleteElements({name}, autoHeal, totalSrcPads);
}

bool Graph::spliceElement(const std::string& elementName, const std::string& linkSrcElement, const std::string& linkSrcPad,
                         const std::vector<std::string>& freeSinkPads, const std::vector<std::string>& freeSrcPads) {
    if (!find(elementName)) return false;
    std::vector<std::pair<std::string, std::string>> sinks, srcs;
    for (const std::string& p : freeSinkPads) sinks.emplace_back(elementName, p);
    for (const std::string& p : freeSrcPads) srcs.emplace_back(elementName, p);
    return spliceChain(linkSrcElement, linkSrcPad, sinks, srcs);
}

bool Graph::spliceChain(const std::string& linkSrcElement, const std::string& linkSrcPad,
                       const std::vector<std::pair<std::string, std::string>>& freeSinkPads,
                       const std::vector<std::pair<std::string, std::string>>& freeSrcPads) {
    int idx = linkFrom(linkSrcElement, linkSrcPad);
    if (idx < 0) return false;
    Connection original = links[idx];

    // Ambiguous pad counts are not auto-spliced.
    if (freeSinkPads.size() > 1 || freeSrcPads.size() > 1) return false;
    if (freeSinkPads.empty() && freeSrcPads.empty()) return false;

    if (freeSinkPads.size() == 1 && freeSrcPads.size() == 1) {
        const auto& [entryElem, entryPad] = freeSinkPads[0];
        const auto& [exitElem, exitPad] = freeSrcPads[0];
        if (!find(entryElem) || !find(exitElem)) return false;
        if (original.srcElement == entryElem || original.sinkElement == exitElem) return false;
        if (wouldCycle(original.srcElement, entryElem) || wouldCycle(exitElem, original.sinkElement)) return false;
        Connection in = original;
        in.sinkElement = entryElem;
        in.sinkPad = entryPad;
        in.sinkPadProps.clear();

        Connection out;
        out.srcElement = exitElem;
        out.srcPad = exitPad;
        out.sinkElement = original.sinkElement;
        out.sinkPad = original.sinkPad;
        out.sinkPadProps = original.sinkPadProps;

        links[idx] = in;
        links.insert(links.begin() + idx + 1, out);
        return true;
    }
    if (freeSinkPads.size() == 1 && freeSrcPads.empty()) {
        const auto& [entryElem, entryPad] = freeSinkPads[0];
        if (!find(entryElem) || original.srcElement == entryElem) return false;
        if (wouldCycle(original.srcElement, entryElem)) return false;
        links[idx].sinkElement = entryElem;
        links[idx].sinkPad = entryPad;
        links[idx].sinkPadProps.clear();
        return true;
    }
    if (freeSinkPads.empty() && freeSrcPads.size() == 1) {
        const auto& [exitElem, exitPad] = freeSrcPads[0];
        if (!find(exitElem) || original.sinkElement == exitElem) return false;
        if (wouldCycle(exitElem, original.sinkElement)) return false;
        links[idx].srcElement = exitElem;
        links[idx].srcPad = exitPad;
        return true;
    }
    return false;
}

// ---- removals

void Graph::dropElement(const std::string& name, Removal* removed) {
    elements.erase(std::remove_if(elements.begin(), elements.end(), [&](const Element& e) { return e.name == name; }),
                   elements.end());
    size_t before = links.size();
    links.erase(std::remove_if(links.begin(), links.end(),
                               [&](const Connection& l) { return l.srcElement == name || l.sinkElement == name; }),
                links.end());
    removed->links += static_cast<int>(before - links.size());
    removed->elements.push_back(name);
    auto owned = [&](const ExposedParam& p) { return p.element == name; };
    exposed.erase(std::remove_if(exposed.begin(), exposed.end(), owned), exposed.end());
    for (TemplateInstance& t : instances) {
        t.params.erase(std::remove_if(t.params.begin(), t.params.end(), owned), t.params.end());
        t.local.erase(name);
    }
    dropEmptyInstances();
}

// An instance without members is gone; the ones inside it move up to its parent.
void Graph::dropEmptyInstances() {
    for (bool dropped = true; dropped;) {
        dropped = false;
        for (size_t i = 0; i < instances.size() && !dropped; ++i) {
            const std::string id = instances[i].id, parent = instances[i].parent;
            const bool used = std::any_of(elements.begin(), elements.end(), [&](const Element& e) { return e.group == id; }) ||
                              std::any_of(instances.begin(), instances.end(), [&](const TemplateInstance& t) { return t.parent == id; });
            if (used) continue;
            instances.erase(instances.begin() + static_cast<long>(i));
            for (TemplateInstance& t : instances) t.local.erase(id);
            dropped = true;
        }
    }
}

Removal Graph::cut(const std::string& srcElement, const std::string& srcPad, const TraitsFn&) {
    Removal removed;
    if (disconnectLink(srcElement, srcPad)) removed.links = 1;
    return removed;
}

Addition Graph::replace(const std::string& srcElement, const std::string& srcPad, const std::string& factory,
                       const std::string& sinkPad, const Props& props, const TraitsFn&) {
    Addition result;
    int old = linkFrom(srcElement, srcPad);
    if (old < 0) return result;
    std::string targetName = links[old].sinkElement;
    double x = 0, y = 0;
    std::vector<TemplateInstance> before = instances;  // the new element takes the old one's place in its template
    std::string group;
    if (const Element* replaced = find(targetName)) {
        x = replaced->x;
        y = replaced->y;
        group = replaced->group;
        dropElement(targetName, &result.removed);
    } else {
        disconnectLink(srcElement, srcPad);
        result.removed.links = 1;
    }
    result.element = addAfter(srcElement, srcPad, factory, sinkPad, props, x, y);
    if (!group.empty() && !result.element.empty()) {
        for (const TemplateInstance& t : before) {
            if (!instance(t.id)) instances.push_back(t);  // the replaced element was its only member
        }
        for (TemplateInstance& t : instances) {
            t.params.erase(std::remove_if(t.params.begin(), t.params.end(), [&](const ExposedParam& p) { return !find(p.element); }),
                           t.params.end());
            t.local.erase(targetName);
        }
        find(result.element)->group = group;
    }
    return result;
}

// ---- the queue shortcut. Its pad names are part of the exception (SPEC 4.4).

std::string Graph::insertQueue(const std::string& srcElement, const std::string& srcPad) {
    int i = linkFrom(srcElement, srcPad);
    if (i < 0) return "";

    Connection original = links[i];
    const Element* src = find(srcElement);
    const Element* sink = find(original.sinkElement);
    Element q;
    q.name = newName(kQueueFactory);
    q.factory = kQueueFactory;
    q.x = (src->x + sink->x) / 2;
    q.y = (src->y + sink->y) / 2;

    // The caps choice stays on the first link. The sink pad settings move to the second.
    // The second link takes the old link's place in the list, so a Request sink keeps its pad order.
    Connection in = original;
    in.sinkElement = q.name;
    in.sinkPad = kQueueSinkPad;
    in.sinkPadProps.clear();
    Connection out;
    out.srcElement = q.name;
    out.srcPad = kQueueSrcPad;
    out.sinkElement = original.sinkElement;
    out.sinkPad = original.sinkPad;
    out.sinkPadProps = original.sinkPadProps;

    elements.push_back(q);
    links[i] = in;
    links.insert(links.begin() + i + 1, out);
    return q.name;
}

bool Graph::removeQueue(const std::string& queueName) {
    const Element* q = find(queueName);
    if (!q || q->factory != kQueueFactory) return false;
    std::vector<int> in = linksInto(queueName);
    if (in.size() != 1) return false;

    int inIndex = in[0];
    int outIndex = linkFrom(queueName, kQueueSrcPad);
    Removal removed;
    if (outIndex < 0) {
        dropElement(queueName, &removed);  // a free output: the queue and its input link simply go
        return true;
    }

    Connection merged = links[inIndex];
    merged.sinkElement = links[outIndex].sinkElement;
    merged.sinkPad = links[outIndex].sinkPad;
    merged.sinkPadProps = links[outIndex].sinkPadProps;
    if (merged.caps.empty()) merged.caps = links[outIndex].caps;

    links[outIndex] = merged;
    links.erase(links.begin() + inIndex);
    dropElement(queueName, &removed);
    return true;
}

namespace {

std::string trimLaunch(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string unfoldContinuations(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size() && (text[i + 1] == '\n' || (text[i + 1] == '\r' && i + 2 < text.size() && text[i + 2] == '\n'))) {
            if (text[i + 1] == '\r') ++i;
            ++i;
            out.push_back(' ');
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

size_t skipSpaces(const std::string& text, size_t pos) {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n')) ++pos;
    return pos;
}

size_t consumeShellToken(const std::string& text, size_t pos) {
    char quote = 0;
    while (pos < text.size()) {
        const char c = text[pos];
        if (quote) {
            if (c == '\\' && quote == '"' && pos + 1 < text.size()) {
                pos += 2;
                continue;
            }
            if (c == quote) quote = 0;
            ++pos;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            ++pos;
            continue;
        }
        if (c == '\\' && pos + 1 < text.size()) {
            pos += 2;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') break;
        ++pos;
    }
    return pos;
}

bool isEnvAssignment(const std::string& token) {
    const size_t eq = token.find('=');
    if (eq == std::string::npos || eq == 0) return false;
    const unsigned char first = static_cast<unsigned char>(token[0]);
    if (!std::isalpha(first) && first != '_') return false;
    for (size_t i = 1; i < eq; ++i) {
        const unsigned char c = static_cast<unsigned char>(token[i]);
        if (!std::isalnum(c) && c != '_') return false;
    }
    return true;
}

bool hasLaunchCommandPrefix(const std::string& text, size_t pos, size_t* after) {
    for (const std::string& cmd : {std::string("gst-launch-1.0"), std::string("gst-launch")}) {
        if (text.compare(pos, cmd.size(), cmd) == 0) {
            const size_t end = pos + cmd.size();
            if (end == text.size() || text[end] == ' ' || text[end] == '\t' || text[end] == '\r' || text[end] == '\n') {
                if (after) *after = end;
                return true;
            }
        }
    }
    return false;
}

bool hasBangSeparator(const std::string& text) {
    char quote = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote) {
            if (c == '\\' && quote == '"' && i + 1 < text.size()) {
                ++i;
                continue;
            }
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            continue;
        }
        if (c == '!') {
            const bool leftOk = i == 0 || std::isspace(static_cast<unsigned char>(text[i - 1]));
            const bool rightOk = i + 1 >= text.size() || std::isspace(static_cast<unsigned char>(text[i + 1]));
            if (leftOk && rightOk) return true;
        }
    }
    return false;
}

}  // namespace

std::string normalizeLaunchText(const std::string& text) {
    std::string unfolded = trimLaunch(unfoldContinuations(text));
    if (unfolded.empty()) return "";

    size_t pos = 0;
    while (pos < unfolded.size()) {
        const size_t start = skipSpaces(unfolded, pos);
        if (start >= unfolded.size()) break;
        const size_t end = consumeShellToken(unfolded, start);
        const std::string token = unfolded.substr(start, end - start);
        if (!isEnvAssignment(token)) break;
        const size_t next = skipSpaces(unfolded, end);
        if (hasLaunchCommandPrefix(unfolded, next, nullptr) || hasBangSeparator(unfolded.substr(next))) {
            pos = next;
        } else {
            break;
        }
    }

    size_t afterCmd = 0;
    if (hasLaunchCommandPrefix(unfolded, pos, &afterCmd)) {
        pos = skipSpaces(unfolded, afterCmd);
        while (pos < unfolded.size()) {
            const size_t end = consumeShellToken(unfolded, pos);
            const std::string flag = unfolded.substr(pos, end - pos);
            const bool known = flag == "-v" || flag == "--verbose" || flag == "-e" || flag == "--eos-on-shutdown" ||
                               flag == "-q" || flag == "--quiet" || flag == "-m" || flag == "--messages" ||
                               flag == "-t" || flag == "--tags" || flag == "-f" || flag == "--no-fault" ||
                               flag == "--no-position";
            if (!known) break;
            pos = skipSpaces(unfolded, end);
        }
    }
    return trimLaunch(unfolded.substr(pos));
}

bool looksLikeLaunchText(const std::string& text) {
    const std::string trimmed = trimLaunch(text);
    if (trimmed.empty() || trimmed[0] == '[' || trimmed[0] == '#') return false;
    if (trimmed.find("\nelement ") != std::string::npos || trimmed.rfind("element ", 0) == 0 ||
        trimmed.find("\nformat=") != std::string::npos || trimmed.rfind("format=", 0) == 0) {
        return false;
    }

    const std::string unfolded = trimLaunch(unfoldContinuations(trimmed));
    size_t pos = 0;
    while (pos < unfolded.size()) {
        const size_t start = skipSpaces(unfolded, pos);
        const size_t end = consumeShellToken(unfolded, start);
        if (!isEnvAssignment(unfolded.substr(start, end - start))) {
            pos = start;
            break;
        }
        pos = skipSpaces(unfolded, end);
    }
    if (hasLaunchCommandPrefix(unfolded, pos, nullptr)) return true;
    return hasBangSeparator(normalizeLaunchText(trimmed));
}

// ---- text form

namespace {

// A value in the text form: backslash, newline and carriage return escaped (conf.cpp reads them back).
std::string escape(const std::string& value) {
    std::string out;
    for (char c : value) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

void put(std::ostringstream& out, const std::string& key, const std::string& value) {
    out << key << "=" << escape(value) << "\n";
}

}  // namespace

std::string Graph::toConf() const { return writeConf(Form::Inline); }

std::string Graph::writeConf(Form form, const ReferencedCopies& copies) const {
    // In the reference form, the members of each copy referenced are written as the copy: "<copy>" for an element,
    // "<member inside the template>.<pad>" for a pad. Every other copy is written inline, so nothing is lost.
    const std::map<std::string, std::string>& owner = copies.owner;  // member or nested instance -> the copy around it
    std::vector<std::pair<const TemplateInstance*, const std::vector<std::pair<std::string, std::string>>*>> referenced;
    for (const auto& [id, values] : copies.copies) {
        if (const TemplateInstance* t = instance(id)) referenced.push_back({t, &values});
    }
    auto end = [&](const std::string& element, const std::string& pad, std::string* outPad) {
        auto copy = owner.find(element);
        if (copy == owner.end()) {
            *outPad = pad;
            return element;
        }
        *outPad = instance(copy->second)->local.at(element) + "." + pad;
        return copy->second;
    };

    std::ostringstream out;
    out << "[gstpipestudio]\nversion=1\n";
    put(out, "name", name);
    out << "complete=" << (complete ? 1 : 0) << "\n";
    // The reader starts numbering after the highest number it reads; referenced members get new names every time.
    if (form == Form::Inline) out << "next=" << nextId << "\n";
    if (revision) out << "revision=" << revision << "\n";

    for (const Element& e : elements) {
        if (owner.count(e.name)) continue;
        out << "\n[element:" << e.name << "]\n";
        put(out, "factory", e.factory);
        if (!e.group.empty()) put(out, "group", e.group);
        for (const auto& r : e.requestSrc) out << "request." << r.first << "=" << r.second << "\n";
        for (const auto& r : e.requestSink) out << "requestsink." << r.first << "=" << r.second << "\n";
        for (const auto& p : e.props) put(out, "prop." + p.first, p.second);
    }
    int written = 0;
    for (const Connection& l : links) {
        auto from = owner.find(l.srcElement), to = owner.find(l.sinkElement);
        if (from != owner.end() && to != owner.end() && from->second == to->second) continue;  // inside one copy
        std::string srcPad, sinkPad;
        out << "\n[link:" << written++ << "]\n";
        put(out, "src", end(l.srcElement, l.srcPad, &srcPad));
        put(out, "srcpad", srcPad);
        put(out, "sink", end(l.sinkElement, l.sinkPad, &sinkPad));
        put(out, "sinkpad", sinkPad);
        if (!l.caps.empty()) put(out, "caps", l.caps);
        for (const auto& p : l.sinkPadProps) put(out, "padprop." + p.first, p.second);
    }
    for (const ExposedParam& p : exposed) {
        std::string property;
        const std::string element = end(p.element, p.property, &property);
        out << "\n[expose:" << p.name << "]\n";
        put(out, "target", element + "." + property);
    }
    for (const auto& [t, values] : referenced) {
        out << "\n[template:" << t->id << "]\n";
        put(out, "template", t->templateName);
        out << "revision=" << t->revision << "\n";
        for (const auto& [param, value] : *values) {
            if (!value.empty()) put(out, "prop." + param, value);
        }
    }
    for (const TemplateInstance& t : instances) {
        if (owner.count(t.id) || std::any_of(referenced.begin(), referenced.end(), [&](const auto& r) { return r.first->id == t.id; }))
            continue;
        out << "\n[template:" << t.id << "]\n";
        put(out, "template", t.templateName);
        out << "revision=" << t.revision << "\n";
        if (!t.parent.empty()) put(out, "parent", t.parent);
        if (!t.signature.empty()) put(out, "signature", t.signature);
        for (const auto& [member, inside] : t.local) put(out, "local." + member, inside);
        for (const ExposedParam& p : t.params) put(out, "param." + p.name, p.element + "." + p.property);
    }
    return out.str();
}

}  // namespace gps
