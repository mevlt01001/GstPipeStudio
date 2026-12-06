// graph.cpp – see graph.h.
#include "model/graph/graph.h"

namespace gps::model {

const std::string* Graph::Template::get(const std::string& key) const {
    for (const auto& kv : keys) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const Graph::Element* Graph::find(const std::string& name) const {
    for (const Element& e : elements_) {
        if (e.name == name) return &e;
    }
    return nullptr;
}

}  // namespace gps::model
