// stock_test.cc – the groups of what can be added, and what a search finds
// among all of it.
// SPDX-License-Identifier: MIT
#include "model/stock/stock.h"

#include <cstdio>
#include <string>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/factoryfilter/factoryfilter.h"
#include "model/kind/kind.h"
#include "testing/check.h"

using gps::model::FactoryEntry;
using gps::model::Kind;
using gps::model::Stock;
using gps::model::StockItem;

namespace {

FactoryEntry Of(const std::string& name, const std::string& long_name,
                const std::string& klass) {
  FactoryEntry f;
  f.factory = name;
  f.long_name = long_name;
  f.klass = klass;
  f.is_source = klass.starts_with("Source");
  f.is_sink = klass.starts_with("Sink");
  return f;
}

std::string Names(const std::vector<StockItem>& items) {
  std::string out;
  for (const StockItem& item : items) {
    out += (out.empty() ? "" : " ") + item.name;
  }
  return out;
}

std::vector<StockItem> Search(const Stock& stock, const std::string& text) {
  gps::model::FactoryFilter filter;
  filter.text = text;
  return stock.Found(filter);
}

}  // namespace

int main() {
  const std::vector<FactoryEntry> factories{
      Of("aasink", "ASCII art video sink", "Sink/Video"),
      Of("autovideosink", "Auto video sink", "Sink/Video"),
      Of("camwarmer", "Warmer colours", "Filter/Effect/Video"),
      Of("v4l2src", "Video (video4linux2) Source", "Source/Video")};
  const Stock stock(factories, {"camera pair"}, {"camwarmer", "gone"});

  std::puts("-- one's own first, then what one meets every day, then all");
  GPS_CHECK_EQ(stock.size(), 5U);
  const auto& groups = stock.groups();
  GPS_CHECK_EQ(groups.size(), 5U);
  GPS_CHECK_EQ(groups[0].title, "Your own elements");
  GPS_CHECK_EQ(Names(groups[0].items), "camwarmer");
  GPS_CHECK(groups[0].items[0].kind == Kind::kOwn);
  GPS_CHECK_EQ(groups[1].title, "Your templates");
  GPS_CHECK(groups[1].items[0].kind == Kind::kTemplate);
  GPS_CHECK_EQ(Names(groups[2].items), "v4l2src");
  GPS_CHECK_EQ(groups[2].items[0].words, "A camera on this computer");
  GPS_CHECK_EQ(Names(groups[3].items), "autovideosink");
  GPS_CHECK(groups[4].all && !groups[3].all);
  GPS_CHECK_EQ(Names(groups[4].items),
               "aasink autovideosink camwarmer v4l2src");

  std::puts("-- a search finds all of them, one's own first");
  GPS_CHECK_EQ(Names(Search(stock, "cam")), "camera pair camwarmer v4l2src");
  GPS_CHECK_EQ(Names(Search(stock, "video")),
               "camwarmer autovideosink v4l2src aasink");

  std::puts("-- a choice leaves elements only, in their order");
  gps::model::FactoryFilter sinks;
  sinks.role = gps::model::RoleChoice::kSink;
  GPS_CHECK_EQ(Names(stock.Found(sinks)), "aasink autovideosink");

  std::puts("-- what comes next: the everyday ones first");
  const std::vector<StockItem> next =
      stock.Of({"aasink", "autovideosink", "stranger"});
  GPS_CHECK_EQ(Names(next), "autovideosink aasink stranger");
  GPS_CHECK_EQ(next[0].words, "A window on the screen");
  GPS_CHECK(Stock().groups().empty());
  return gps::testing::Finish("stock_test");
}
