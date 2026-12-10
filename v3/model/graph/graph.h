// graph.h – a pipeline document as it is held in memory.
// Secret (C38): the representation of the document. Step 1 holds what a .conf file carries (positions are not kept,
// v2 decision); editing operations arrive with doc.editrules in step 6.
#pragma once

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "model/padkey/padkey.h"

namespace gps::model {

class Graph {
public:
    struct Header {
        std::string name = "pipeline";
        bool complete = false;
        int next = 0;      // the number new element names continue from
        int revision = 0;
    };
    struct Element {
        std::string name, factory, group;            // group: the template copy the element belongs to, "" = none
        std::map<std::string, std::string> props;
        std::map<std::string, int> requestSrc, requestSink;
    };
    struct Link {
        SrcPadKey src;
        SinkPadKey sink;
        std::string caps;
        std::map<std::string, std::string> sinkPadProps;
    };
    struct Expose {  // a run-time parameter
        std::string name, element, property;
    };
    struct Template {  // a template copy, kept as written; step 2 gives it meaning
        std::string id;
        std::vector<std::pair<std::string, std::string>> keys;
        const std::string* get(const std::string& key) const;
    };

    const Header& header() const { return header_; }
    const std::vector<Element>& elements() const { return elements_; }
    const std::vector<Link>& links() const { return links_; }
    const std::vector<Expose>& exposed() const { return exposed_; }
    const std::vector<Template>& templates() const { return templates_; }
    const Element* find(const std::string& name) const;

    void setHeader(const Header& header) { header_ = header; }
    void add(const Element& e) { elements_.push_back(e); }
    void add(const Link& l) { links_.push_back(l); }
    void add(const Expose& x) { exposed_.push_back(x); }
    void add(const Template& t) { templates_.push_back(t); }

private:
    Header header_;
    std::vector<Element> elements_;
    std::vector<Link> links_;
    std::vector<Expose> exposed_;
    std::vector<Template> templates_;
};

// New element names: the factory with '_' for every other character, '_' and the document's next number.
class ElementNames {
public:
    explicit ElementNames(const Graph& doc = {});  // none of the document's own names
    std::string fresh(const std::string& factory);
    int next() const { return next_; }  // Header::next, after the names given so far

private:
    int next_;
    std::set<std::string> used_;
};
// The number such a name ends with, "avidemux_12" -> 12, or -1.
int suffixOf(const std::string& name);

}  // namespace gps::model
