// stock.h – what there is to add to a pipeline, as a list in groups.
// Secret: which groups there are and their order (the user's own first, then
// the everyday ones, then all from A to Z), what is told of each thing, and
// that a search looks through all of them at once.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_STOCK_STOCK_H_
#define GPS_MODEL_STOCK_STOCK_H_

#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"
#include "model/kind/kind.h"

namespace gps::model {

struct StockItem {
  std::string name;           // a factory's, or a template's
  Kind kind = Kind::kFilter;  // kTemplate: name is a template's
  std::string words;          // what it does, in a few words
  std::string more;           // its long name and class; "": nothing to add
  bool nvidia = false;
  std::string typed = "";  // what one may type for it: "webcam usb"
  bool everyday = false;
};
struct StockGroup {
  std::string title;
  std::vector<StockItem> items;
  bool all = false;  // everything from A to Z: too many to be open at first
};

class Stock {
 public:
  Stock() = default;
  // own: the factories the user made.
  Stock(const std::vector<FactoryEntry>& factories,
        const std::vector<std::string>& templates,
        const std::set<std::string>& own);

  std::size_t size() const { return factories_.size() + templates_.size(); }
  const std::vector<StockGroup>& groups() const { return groups_; }
  // What a search or a choice leaves, the best first, the user's own before
  // that; a template has neither role nor pads: only a text finds it.
  std::vector<StockItem> Found(const FactoryFilter& filter) const;
  // These factories, the everyday ones first; one it does not know has only
  // its name.
  std::vector<StockItem> Of(std::vector<std::string> factories) const;

 private:
  StockItem ItemOf(const FactoryEntry& factory) const;

  std::vector<FactoryEntry> factories_;
  std::vector<std::string> templates_;
  std::set<std::string> own_;
  std::vector<StockGroup> groups_;
};

}  // namespace gps::model

#endif  // GPS_MODEL_STOCK_STOCK_H_
