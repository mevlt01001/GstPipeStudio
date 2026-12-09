// templates.cpp – see templates.h. v2 pipeline/conf/conf.cpp read() and pipeline/templates/templates.cpp
// placeReference(), insertCopy(), setParam().
#include "doc/templates/templates.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include "doc/conffile/conffile.h"
#include "gst/value/caps.h"
#include "os/files/files.h"

namespace gps::doc {
namespace {

using model::Graph;

const char* const kTemplatesFolder = "templates";

bool isReference(const Graph& doc, const Graph::Template& t) {
    if (t.get("parent")) return false;
    const bool holds = std::any_of(doc.elements().begin(), doc.elements().end(), [&](const auto& e) { return e.group == t.id; }) ||
                       std::any_of(doc.templates().begin(), doc.templates().end(), [&](const auto& o) {
                           const std::string* parent = o.get("parent");
                           return parent && *parent == t.id;
                       });
    return !holds;
}

// New element names as v2 made them: the factory, non-alphanumerics as '_', then the document's next number.
class Names {
public:
    explicit Names(const Graph& doc) : next_(doc.header().next) {
        for (const auto& e : doc.elements()) used_.insert(e.name);
    }
    std::string fresh(const std::string& factory) {
        std::string base;
        for (char c : factory) base += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
        for (;;) {
            std::string name = base + "_" + std::to_string(next_++);
            if (used_.insert(name).second) return name;
        }
    }
    int next() const { return next_; }

private:
    int next_;
    std::set<std::string> used_;
};

struct Placed {
    std::vector<Graph::Element> elements;
    std::vector<Graph::Link> links;
    std::map<std::string, std::string> byInside;  // the name in the template -> the placed name
};

// The caps text a caps-field parameter reads and writes; nullptr when it names none.
std::string* capsTextOf(Placed& p, const std::string& element, const std::string& pad) {
    if (pad.empty()) {
        for (auto& e : p.elements) {
            if (e.name != element) continue;
            if (auto own = e.props.find("caps"); own != e.props.end()) return &own->second;
        }
        std::string* only = nullptr;
        int count = 0;
        for (auto& l : p.links) {
            if (l.src.element == element && ++count == 1) only = &l.caps;
        }
        return count == 1 ? only : nullptr;
    }
    const auto key = model::srcFromText(element, pad);
    for (auto& l : p.links) {
        if (key && l.src == *key) return &l.caps;
    }
    return nullptr;
}

// One parameter value onto the placed content: "property", "caps.<field>" or "<srcpad>.caps.<field>".
std::optional<std::string> setParam(Placed& p, const Graph::Expose& param, const std::string& value) {
    const std::string& prop = param.property;
    const size_t at = prop.rfind("caps.");
    if (at != std::string::npos && (at == 0 || prop[at - 1] == '.') && at + 5 < prop.size()) {
        const std::string pad = at == 0 ? "" : prop.substr(0, at - 1);
        std::string* caps = capsTextOf(p, param.element, pad);
        if (!caps) return "parameter " + param.name + ": " + param.element + " has no caps to hold " + prop;
        if (auto why = gst::setCapsField(*caps, prop.substr(at + 5), value)) return "parameter " + param.name + ": " + *why;
        return std::nullopt;
    }
    for (auto& e : p.elements) {
        if (e.name != param.element) continue;
        if (value.empty()) e.props.erase(prop);
        else e.props[prop] = value;
        return std::nullopt;
    }
    return "parameter " + param.name + ": its element " + param.element + " is not in the template";
}

std::variant<Placed, std::string> place(const Graph& tmpl, const Graph::Template& ref, Names& names) {
    Placed p;
    for (const auto& e : tmpl.elements()) {
        Graph::Element copy = e;
        copy.name = names.fresh(e.factory);
        copy.group.clear();
        p.byInside[e.name] = copy.name;
        p.elements.push_back(std::move(copy));
    }
    for (const auto& l : tmpl.links()) {
        Graph::Link copy = l;
        copy.src.element = p.byInside[l.src.element];
        copy.sink.element = p.byInside[l.sink.element];
        p.links.push_back(std::move(copy));
    }
    for (const auto& [key, value] : ref.keys) {
        if (key.rfind("prop.", 0) != 0) continue;
        const std::string name = key.substr(5);
        auto param = std::find_if(tmpl.exposed().begin(), tmpl.exposed().end(), [&](const auto& x) { return x.name == name; });
        if (param == tmpl.exposed().end()) return "it has no parameter " + name;
        Graph::Expose placed = *param;
        placed.element = p.byInside[param->element];
        if (auto why = setParam(p, placed, value)) return *why;
    }
    return p;
}

}  // namespace

std::variant<Graph, std::string> expand(const Graph& doc, const TemplateSource& source) {
    Names names(doc);
    std::map<std::string, Placed> placed;  // reference id -> what it became
    std::vector<Graph::Template> kept;
    for (const auto& t : doc.templates()) {
        if (!isReference(doc, t)) {
            kept.push_back(t);
            continue;
        }
        const std::string& name = *t.get("template");  // doc.conffile made sure it is there
        auto tmpl = source(name);
        if (auto* why = std::get_if<std::string>(&tmpl)) return "template " + name + ": " + *why;
        auto p = place(std::get<Graph>(tmpl), t, names);
        if (auto* why = std::get_if<std::string>(&p)) return "template " + name + ": " + *why;
        placed[t.id] = std::get<Placed>(std::move(p));
    }

    // "<copy>" with "<member>.<rest>" reaches the member it placed.
    auto reach = [&](std::string& element, std::string& rest) {
        auto copy = placed.find(element);
        if (copy == placed.end()) return true;
        const auto split = model::splitMember(rest);
        if (!split) return false;
        auto member = copy->second.byInside.find(split->first);
        if (member == copy->second.byInside.end()) return false;
        element = member->second;
        rest = split->second;
        return true;
    };

    Graph out;
    Graph::Header header = doc.header();
    header.next = names.next();
    out.setHeader(header);
    for (const auto& e : doc.elements()) out.add(e);
    for (const auto& [id, p] : placed) {
        for (const auto& e : p.elements) out.add(e);
        for (const auto& l : p.links) out.add(l);
    }
    for (Graph::Link l : doc.links()) {
        if (!reach(l.src.element, l.src.templateName) || !reach(l.sink.element, l.sink.name))
            return "link " + model::displayName(l.src) + " -> " + model::displayName(l.sink) + " names a member its template does not have";
        out.add(l);
    }
    for (Graph::Expose x : doc.exposed()) {
        if (!reach(x.element, x.property)) return "expose '" + x.name + "' names a member its template does not have";
        out.add(x);
    }
    for (const auto& t : kept) out.add(t);
    return out;
}

namespace {

TemplateSource fileSourceIn(const std::string& folder, const std::vector<std::string>& libraries,
                            std::shared_ptr<std::vector<std::string>> opening) {
    return [=](const std::string& name) -> std::variant<Graph, std::string> {
        if (std::find(opening->begin(), opening->end(), name) != opening->end()) return std::string("it contains itself");
        std::vector<std::string> folders{folder + "/" + kTemplatesFolder};
        folders.insert(folders.end(), libraries.begin(), libraries.end());
        for (const std::string& dir : folders) {
            const std::string path = dir + "/" + os::safeName(name) + ".conf";
            const auto text = os::readFile(path);
            if (!text) continue;
            auto read = readConf(*text);
            if (auto* e = std::get_if<ConfError>(&read)) return path + ": " + e->text();
            opening->push_back(name);
            auto opened = expand(std::get<Graph>(read), fileSourceIn(os::folderOf(path), libraries, opening));
            opening->pop_back();
            return opened;
        }
        std::string looked;
        for (const std::string& dir : folders) looked += (looked.empty() ? "" : ", ") + dir;
        return "not found in " + looked;
    };
}

}  // namespace

TemplateSource fileSource(const std::string& folder, const std::vector<std::string>& libraries) {
    return fileSourceIn(folder, libraries, std::make_shared<std::vector<std::string>>());
}

}  // namespace gps::doc
