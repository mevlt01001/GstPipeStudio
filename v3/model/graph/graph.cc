// graph.cc – see graph.h.
// SPDX-License-Identifier: MIT
#include "model/graph/graph.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>

namespace gps::model {

const std::string* Graph::Template::Get(const std::string& key) const {
  for (const auto& kv : keys) {
    if (kv.first == key) return &kv.second;
  }
  return nullptr;
}

const Graph::Element* Graph::Find(const std::string& name) const {
  for (const Element& e : elements_) {
    if (e.name == name) return &e;
  }
  return nullptr;
}

bool Graph::Holds(const std::string& copy) const {
  return std::any_of(elements_.begin(), elements_.end(),
                     [&](const Element& e) { return e.group == copy; }) ||
         std::any_of(templates_.begin(), templates_.end(),
                     [&](const Template& t) {
                       const std::string* parent = t.Get("parent");
                       return parent && *parent == copy;
                     });
}

bool Graph::IsReference(const Template& copy) const {
  return !copy.Get("parent") && !Holds(copy.id);
}

ElementNames::ElementNames(const Graph& doc) : next_(doc.header().next) {
  for (const Graph::Element& e : doc.elements()) used_.insert(e.name);
  for (const Graph::Template& t : doc.templates()) {
    used_.insert(t.id);  // a link names either
  }
}

std::string ElementNames::Fresh(const std::string& factory) {
  std::string base;
  for (char c : factory) {
    base += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
  }
  for (;;) {
    std::string name = base + "_" + std::to_string(next_++);
    if (used_.insert(name).second) return name;
  }
}

int SuffixOf(const std::string& name) {
  const size_t u = name.rfind('_');
  if (u == std::string::npos || u + 1 >= name.size() || name.size() - u > 9) {
    return -1;
  }
  for (size_t i = u + 1; i < name.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(name[i]))) return -1;
  }
  return std::stoi(name.substr(u + 1));
}

}  // namespace gps::model
