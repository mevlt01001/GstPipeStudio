// stock.cc – see stock.h.
// SPDX-License-Identifier: MIT
#include "model/stock/stock.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/everyday/everyday.h"
#include "model/factoryfilter/factoryfilter.h"
#include "model/kind/kind.h"
#include "search/search.h"

namespace gps::model {
namespace {

StockItem Template(const std::string& name) {
  return {name, Kind::kTemplate, "A pipeline of yours, as one box",
          "",   false,           "template",
          true};
}

}  // namespace

Stock::Stock(const std::vector<FactoryEntry>& factories,
             const std::vector<std::string>& templates,
             const std::set<std::string>& own)
    : factories_(factories), templates_(templates), own_(own) {
  StockGroup mine{"Your own elements", {}, false};
  StockGroup all{"All elements, A to Z", {}, true};
  for (const FactoryEntry& f : factories_) {
    all.items.push_back(ItemOf(f));
    if (own_.contains(f.factory)) mine.items.push_back(all.items.back());
  }
  if (!mine.items.empty()) groups_.push_back(std::move(mine));
  if (!templates_.empty()) {
    StockGroup group{"Your templates", {}, false};
    for (const std::string& name : templates_) {
      group.items.push_back(Template(name));
    }
    groups_.push_back(std::move(group));
  }
  for (const InstalledGroup& everyday : EverydayAmong(factories_)) {
    StockGroup group{std::string(everyday.title), {}, false};
    for (const FactoryEntry* f : everyday.factories) {
      group.items.push_back(ItemOf(*f));
    }
    groups_.push_back(std::move(group));
  }
  if (!all.items.empty()) groups_.push_back(std::move(all));
}

StockItem Stock::ItemOf(const FactoryEntry& f) const {
  std::string more = f.long_name;
  if (!f.klass.empty()) more += (more.empty() ? "" : "\n") + f.klass;
  const Everyday* e = EverydayOf(f.factory);
  return {f.factory,       KindOf(f, own_), WhatItDoes(f),
          std::move(more), f.nvidia,        e ? std::string(e->search) : "",
          e != nullptr};
}

std::vector<StockItem> Stock::Found(const FactoryFilter& filter) const {
  std::vector<StockItem> found;
  FactoryFilter text_only;
  text_only.text = filter.text;
  if (filter == text_only) {
    const search::Typed typed(filter.text);
    for (const std::string& name : templates_) {
      if (typed.Rank({name, "template", "", true})) {
        found.push_back(Template(name));
      }
    }
  }
  for (const FactoryEntry& f : Filtered(filter, factories_)) {
    found.push_back(ItemOf(f));
  }
  if (!filter.text.empty()) {
    std::ranges::stable_sort(
        found, std::ranges::greater{}, [](const StockItem& item) {
          return item.kind == Kind::kTemplate || item.kind == Kind::kOwn;
        });
  }
  return found;
}

std::vector<StockItem> Stock::Of(std::vector<std::string> factories) const {
  EverydayFirst(factories);
  std::map<std::string, const FactoryEntry*> known;
  for (const FactoryEntry& f : factories_) known.emplace(f.factory, &f);
  std::vector<StockItem> out;
  out.reserve(factories.size());
  for (std::string& name : factories) {
    const auto f = known.find(name);
    if (f == known.end()) {
      out.push_back({std::move(name), Kind::kFilter, "", "", false});
    } else {
      out.push_back(ItemOf(*f->second));
    }
  }
  return out;
}

}  // namespace gps::model
