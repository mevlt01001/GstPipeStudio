// conffile.cpp – see conffile.h.
#include "doc/conffile/conffile.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>

namespace gps::doc {
namespace {

using model::Graph;

std::string unescape(const std::string& value) {
    std::string out;
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '\\' || i + 1 >= value.size()) {
            out += value[i];
            continue;
        }
        const char next = value[++i];
        out += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
    }
    return out;
}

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

bool validName(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    });
}

// The number a name ends with, "avidemux_12" -> 12, or -1: new names continue after the highest one.
int suffixOf(const std::string& name) {
    const size_t u = name.rfind('_');
    if (u == std::string::npos || u + 1 >= name.size() || name.size() - u > 9) return -1;
    for (size_t i = u + 1; i < name.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) return -1;
    }
    return std::stoi(name.substr(u + 1));
}

int count(const std::string& text) { return std::max(0, std::atoi(text.c_str())); }

bool startsWith(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

struct Section {
    std::string kind, name;
    int line = 0;
    std::vector<std::pair<std::string, std::string>> keys;

    const std::string* get(const std::string& key) const {
        for (const auto& kv : keys) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

void put(std::ostringstream& out, const std::string& key, const std::string& value) { out << key << "=" << escape(value) << "\n"; }

}  // namespace

std::variant<Graph, ConfError> readConf(std::string_view text) {
    // 1. Cut the text into sections.
    std::vector<Section> sections;
    std::istringstream in{std::string(text)};
    std::string raw;
    int lineNo = 0;
    while (std::getline(in, raw)) {
        ++lineNo;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        if (raw.empty() || raw[0] == '#') continue;
        if (raw[0] == '[') {
            if (raw.back() != ']') return ConfError{lineNo, "unclosed section header"};
            const std::string head = raw.substr(1, raw.size() - 2);
            const size_t colon = head.find(':');
            Section s;
            s.kind = head.substr(0, colon);
            if (colon != std::string::npos) s.name = head.substr(colon + 1);
            s.line = lineNo;
            sections.push_back(s);
            continue;
        }
        const size_t eq = raw.find('=');
        if (eq == std::string::npos) return ConfError{lineNo, "expected key=value"};
        if (sections.empty()) return ConfError{lineNo, "key before the first section"};
        sections.back().keys.emplace_back(raw.substr(0, eq), unescape(raw.substr(eq + 1)));
    }

    // 2. Read them in order.
    Graph graph;
    Graph::Header header;
    bool hasHeader = false;
    std::set<std::string> elementNames, exposeNames, templateIds;
    for (const Section& s : sections) {
        if (s.kind == "gstpipestudio") {
            hasHeader = true;
            const std::string* version = s.get("version");
            if (!version || *version != "1") return ConfError{s.line, "unsupported version"};
            if (const std::string* v = s.get("name")) header.name = *v;
            if (const std::string* v = s.get("complete")) header.complete = *v == "1";
            if (const std::string* v = s.get("next")) header.next = std::max(header.next, count(*v));
            if (const std::string* v = s.get("revision")) header.revision = count(*v);
        } else if (s.kind == "element") {
            if (!validName(s.name)) return ConfError{s.line, "bad element name '" + s.name + "'"};
            if (!elementNames.insert(s.name).second) return ConfError{s.line, "a second element named " + s.name};
            const std::string* factory = s.get("factory");
            if (!factory || factory->empty()) return ConfError{s.line, "element without factory"};
            Graph::Element e;
            e.name = s.name;
            e.factory = *factory;
            for (const auto& kv : s.keys) {
                if (kv.first == "group") e.group = kv.second;
                else if (startsWith(kv.first, "prop.")) e.props[kv.first.substr(5)] = kv.second;
                else if (startsWith(kv.first, "request.")) e.requestSrc[kv.first.substr(8)] = count(kv.second);
                else if (startsWith(kv.first, "requestsink.")) e.requestSink[kv.first.substr(12)] = count(kv.second);
            }
            graph.add(e);
            header.next = std::max(header.next, suffixOf(e.name) + 1);
        } else if (s.kind == "link") {
            const std::string *src = s.get("src"), *srcPad = s.get("srcpad"), *sink = s.get("sink"), *sinkPad = s.get("sinkpad");
            if (!src || !srcPad || !sink || !sinkPad) return ConfError{s.line, "link needs src, srcpad, sink and sinkpad"};
            const auto key = model::srcFromText(*src, *srcPad);
            if (!key || sinkPad->empty()) return ConfError{s.line, "link has an empty pad"};
            Graph::Link l;
            l.src = *key;
            l.sink = {*sink, *sinkPad};
            if (const std::string* caps = s.get("caps")) l.caps = *caps;
            for (const auto& kv : s.keys) {
                if (startsWith(kv.first, "padprop.")) l.sinkPadProps[kv.first.substr(8)] = kv.second;
            }
            graph.add(l);
        } else if (s.kind == "expose") {
            const std::string* target = s.get("target");
            const size_t dot = target ? target->find('.') : std::string::npos;
            if (dot == std::string::npos || s.name.empty()) return ConfError{s.line, "expose needs target=element.property"};
            if (!exposeNames.insert(s.name).second) return ConfError{s.line, "a second parameter named " + s.name};
            graph.add(Graph::Expose{s.name, target->substr(0, dot), target->substr(dot + 1)});
        } else if (s.kind == "template") {
            if (s.name.empty() || !templateIds.insert(s.name).second) return ConfError{s.line, "template section needs a unique id"};
            const std::string* name = s.get("template");
            if (!name || name->empty()) return ConfError{s.line, "template section needs a name"};
            graph.add(Graph::Template{s.name, s.keys});
        }
    }
    if (!hasHeader) return ConfError{1, "missing [gstpipestudio] section"};
    graph.setHeader(header);
    return graph;
}

std::string writeConf(const Graph& graph) {
    std::ostringstream out;
    const Graph::Header& h = graph.header();
    out << "[gstpipestudio]\nversion=1\n";
    put(out, "name", h.name);
    out << "complete=" << (h.complete ? 1 : 0) << "\n";
    out << "next=" << h.next << "\n";
    if (h.revision) out << "revision=" << h.revision << "\n";
    for (const Graph::Element& e : graph.elements()) {
        out << "\n[element:" << e.name << "]\n";
        put(out, "factory", e.factory);
        if (!e.group.empty()) put(out, "group", e.group);
        for (const auto& r : e.requestSrc) out << "request." << r.first << "=" << r.second << "\n";
        for (const auto& r : e.requestSink) out << "requestsink." << r.first << "=" << r.second << "\n";
        for (const auto& p : e.props) put(out, "prop." + p.first, p.second);
    }
    int n = 0;
    for (const Graph::Link& l : graph.links()) {
        out << "\n[link:" << n++ << "]\n";
        put(out, "src", l.src.element);
        put(out, "srcpad", model::padText(l.src));
        put(out, "sink", l.sink.element);
        put(out, "sinkpad", l.sink.name);
        if (!l.caps.empty()) put(out, "caps", l.caps);
        for (const auto& p : l.sinkPadProps) put(out, "padprop." + p.first, p.second);
    }
    for (const Graph::Expose& x : graph.exposed()) {
        out << "\n[expose:" << x.name << "]\n";
        put(out, "target", x.element + "." + x.property);
    }
    for (const Graph::Template& t : graph.templates()) {
        out << "\n[template:" << t.id << "]\n";
        for (const auto& kv : t.keys) put(out, kv.first, kv.second);
    }
    return out.str();
}

}  // namespace gps::doc
