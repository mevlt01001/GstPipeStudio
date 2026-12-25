// library_test.cc – a factory is asked once; Prefetch brings what is missing;
// Refresh forgets; running is passed through.
// SPDX-License-Identifier: MIT
#include "doc/library/library.h"

#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

// Counts the catalog questions that reach the engine.
struct Counting : gps::testing::FakeEngine {
  int factory = 0;
  int factories = 0;
  int refreshed = 0;
  std::variant<gps::model::FactoryInfo, std::string> Factory(
      const std::string& name) override {
    ++factory;
    return FakeEngine::Factory(name);
  }
  std::vector<gps::model::FactoryEntry> Factories() override {
    ++factories;
    return FakeEngine::Factories();
  }
  void Refresh() override { ++refreshed; }
};

}  // namespace

int main() {
  Counting engine;
  engine.Knows("videotestsrc", "<src");
  engine.Knows("fakesink", "sink");
  gps::doc::Library library(engine);

  std::puts("-- a factory is asked once, a missing one too");
  GPS_CHECK(std::holds_alternative<gps::model::FactoryInfo>(
      library.Factory("videotestsrc")));
  library.Factory("videotestsrc");
  GPS_CHECK_EQ(engine.factory, 1);
  GPS_CHECK(std::holds_alternative<std::string>(library.Factory("none")));
  library.Factory("none");
  GPS_CHECK_EQ(engine.factory, 2);
  GPS_CHECK_EQ(library.Factories().size(), 2U);
  library.Factories();
  GPS_CHECK_EQ(engine.factories, 1);

  std::puts("-- Prefetch asks only what is missing");
  GPS_CHECK(library.Missing({"videotestsrc", "fakesink"}) ==
            std::vector<std::string>{"fakesink"});
  library.Prefetch({"videotestsrc", "fakesink"});
  GPS_CHECK_EQ(engine.factory, 3);
  GPS_CHECK(library.Missing({"videotestsrc", "fakesink"}).empty());
  library.Factory("fakesink");
  GPS_CHECK_EQ(engine.factory, 3);

  std::puts("-- Refresh forgets, and the engine refreshes");
  engine.Knows("none", "sink");  // installed since
  library.Refresh();
  GPS_CHECK_EQ(engine.refreshed, 1);
  GPS_CHECK(
      std::holds_alternative<gps::model::FactoryInfo>(library.Factory("none")));
  GPS_CHECK_EQ(engine.factory, 4);

  std::puts("-- running is passed through");
  int validated = 0;
  engine.on_validate = [&](const gps::model::Plan&,
                           const gps::engine::CancelToken&) {
    ++validated;
    return gps::engine::Report{};
  };
  library.Validate({}, {}, gps::engine::CancelToken{});
  library.Validate({}, {}, gps::engine::CancelToken{});
  GPS_CHECK_EQ(validated, 2);
  GPS_CHECK(std::get<std::string>(
                library.Import("x", 0, gps::engine::CancelToken{})) == "fake");
  return gps::testing::Finish("library_test");
}
