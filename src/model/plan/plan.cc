// plan.cc – see plan.h.
// SPDX-License-Identifier: MIT
#include "model/plan/plan.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "model/padkey/padkey.h"

namespace gps::model {
namespace {

bool ValidName(const std::string& name) {
  return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
  });
}

PlanError Error(const std::string& message) { return PlanError{message}; }

}  // namespace

const Plan::Element* Plan::Find(const std::string& name) const {
  for (const Element& e : elements) {
    if (e.name == name) return &e;
  }
  return nullptr;
}

const Plan::Param* Plan::param(const std::string& name) const {
  for (const Param& p : params) {
    if (p.name == name) return &p;
  }
  return nullptr;
}

std::optional<PlanError> Check(const Plan& plan) {
  std::map<std::string, size_t> index;
  for (size_t i = 0; i < plan.elements.size(); ++i) {
    const Plan::Element& e = plan.elements[i];
    if (!ValidName(e.name)) return Error("bad element name '" + e.name + "'");
    if (e.factory.empty()) {
      return Error("element " + e.name + " has no factory");
    }
    if (!index.emplace(e.name, i).second) {
      return Error("two elements are named " + e.name);
    }
    for (const auto& r : e.request_src) {
      if (r.second < 0) {
        return Error("element " + e.name +
                     ": a request pad count cannot be negative");
      }
    }
  }

  std::vector<std::vector<size_t>> downstream(plan.elements.size());
  std::vector<size_t> incoming(plan.elements.size());
  std::set<SrcPadKey> src_pads;
  std::set<SinkPadKey> sink_pads;
  for (const Plan::Link& l : plan.links) {
    const auto from = index.find(l.src.element),
               to = index.find(l.sink.element);
    if (from == index.end() || to == index.end() ||
        l.src.template_name.empty() || l.sink.name.empty()) {
      return Error("link " + l.src.element + " -> " + l.sink.element +
                   " names a missing element or an empty pad");
    }
    if (!src_pads.insert(l.src).second) {
      return Error("src pad " + DisplayName(l.src) + " has two links");
    }
    if (!l.sink.IsRequestTemplate() && !sink_pads.insert(l.sink).second) {
      return Error("sink pad " + DisplayName(l.sink) + " has two links");
    }
    downstream[from->second].push_back(to->second);
    ++incoming[to->second];
  }
  // Without a cycle, taking away the elements that have no input left reaches
  // every element.
  std::vector<size_t> ready;
  for (size_t i = 0; i < incoming.size(); ++i) {
    if (incoming[i] == 0) ready.push_back(i);
  }
  for (size_t i = 0; i < ready.size(); ++i) {
    for (size_t next : downstream[ready[i]]) {
      if (--incoming[next] == 0) ready.push_back(next);
    }
  }
  if (ready.size() != plan.elements.size()) {
    return Error("the links make a cycle");
  }

  std::set<std::string> names;
  for (const Plan::Param& p : plan.params) {
    if (p.name.empty() || !names.insert(p.name).second) {
      return Error("parameter '" + p.name + "' is empty or named twice");
    }
    if (!index.count(p.element) || p.property.empty()) {
      return Error("parameter '" + p.name +
                   "' names a missing element or property");
    }
  }
  return std::nullopt;
}

std::optional<PlanError> CheckInstalled(const Imported& imported) {
  if (imported.not_installed.empty()) return std::nullopt;
  std::string names;
  for (const std::string& factory : imported.not_installed) {
    names += (names.empty() ? "" : ", ") + factory;
  }
  return Error("not installed on this computer: " + names);
}

std::optional<PlanError> CheckValues(const Plan& plan,
                                     const ParamValues& values) {
  for (const auto& v : values) {
    if (plan.param(v.first)) continue;
    std::string known;
    for (const Plan::Param& p : plan.params) {
      known += (known.empty() ? "" : ", ") + p.name;
    }
    return Error("unknown parameter: " + v.first + ". This pipeline has " +
                 (known.empty() ? "none" : "these: " + known));
  }
  return std::nullopt;
}

}  // namespace gps::model
