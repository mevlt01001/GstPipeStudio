// draft_test.cc – forge.draft: texts go into an element's file, and are kept
// here when another program changed it or it refuses them.
// SPDX-License-Identifier: MIT
#include "forge/draft/draft.h"

#include <cstdio>
#include <string>
#include <variant>

#include "engine/api/tests/fake.h"
#include "forge/spec/spec.h"
#include "forge/workshop/workshop.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::forge::Draft;
using gps::forge::Workshop;
using gps::testing::Contains;

namespace {

const char* const kMine = "on frame(f):\n    print(1)\n";
const char* const kTheirs = "on frame(f):\n    print(2)\n";
const char* const kWrong = "on frame(f):\n    print(nosuch)\n";

std::string Helpers(const Workshop& shop) {
  for (const auto& p : shop.PartsOf("el").parts) {
    if (p.name == "helpers") return p.text;
  }
  return "";
}

}  // namespace

int main() {
  const gps::os::TempFolder folder("gps-draft");
  gps::testing::FakeEngine engine;
  engine.Knows("identity", "sink|<src");
  Workshop shop(engine, {folder.path(), ""});
  Workshop other(engine, {folder.path(), ""});  // another program's
  GPS_CHECK(shop.Create(gps::forge::Starter(
                            "el", "El", gps::forge::Archetype::kVideoFilter))
                .index() == 0);
  Draft draft(shop, "el");

  std::puts("-- written, and not again");
  draft.HoldScript(kMine);
  draft.Hold("helpers", "int a;");
  GPS_CHECK(!draft.stuck());
  GPS_CHECK(draft.Write() && draft.held().empty() && !draft.Changed());
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kMine));
  GPS_CHECK_EQ(Helpers(shop), "int a;\n");
  draft.HoldScript(kMine);
  GPS_CHECK(!draft.Write() && draft.held().empty());

  std::puts("-- refused: kept, with why");
  draft.HoldScript(kWrong);
  draft.Hold("helpers", "// gps:end helpers");
  GPS_CHECK(!draft.Write() && draft.stuck());
  GPS_CHECK(Contains(draft.held().at("work").why, "nosuch"));
  GPS_CHECK(Contains(draft.held().at("helpers").why, "cannot be written"));
  draft.Hold("helpers", "int b;");
  GPS_CHECK(draft.Write() && Helpers(shop) == "int b;\n");

  std::puts("-- another hole changed by another program: no quarrel");
  GPS_CHECK(other.SetHole("el", "helpers", "int c;").index() == 0);
  GPS_CHECK(draft.Changed());
  draft.HoldScript(kMine);
  draft.Write();
  GPS_CHECK(!draft.stuck() && Helpers(shop) == "int c;\n");

  std::puts("-- the same one: neither is lost until one is chosen");
  draft.HoldScript(kWrong);
  draft.Write();
  GPS_CHECK_EQ(other.SetScript("el", kTheirs).status, "ok");
  draft.Know();
  draft.HoldScript(kMine);
  GPS_CHECK(!draft.Write() && draft.stuck() && draft.held().at("work").theirs);
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kTheirs));
  draft.KeepMine("work");
  GPS_CHECK(draft.Write() && !draft.stuck());
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kMine));
  GPS_CHECK_EQ(other.SetScript("el", kTheirs).status, "ok");
  draft.HoldScript(kWrong);
  draft.Write();
  draft.TakeTheirs("work");
  GPS_CHECK(!draft.stuck() && !draft.Write());
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kTheirs));

  std::puts("-- both wrote the same: nothing to choose");
  GPS_CHECK_EQ(other.SetScript("el", kMine).status, "ok");
  draft.HoldScript(kMine);
  GPS_CHECK(!draft.Write() && !draft.stuck());

  std::puts("-- the definition changed: the script's C++ is no other work");
  draft.HoldScript(kWrong);
  draft.Write();
  auto spec = gps::forge::Starter("el", "El", {});
  spec.archetype = gps::forge::Archetype::kVideoFilter;
  for (auto& p : spec.ports) p.caps_detail = "RGBA";
  gps::forge::Property nosuch;
  nosuch.name = "nosuch";
  spec.properties.push_back(nosuch);
  GPS_CHECK(shop.Update("el", spec).index() == 0);
  GPS_CHECK(draft.Write() && !draft.stuck());  // it fits now
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kWrong));

  std::puts("-- a broken file: kept, then written in the repaired one");
  std::string text = std::get<gps::forge::Source>(shop.source("el")).text;
  const std::string mark = "// gps:hole work\n";
  text.erase(text.find(mark), mark.size());
  GPS_CHECK(!gps::os::WriteFileAtomic(folder.path() + "/el/el.cpp", text));
  draft.HoldScript(kMine);
  GPS_CHECK(!draft.Write() && draft.stuck() && !draft.Broken().empty());
  GPS_CHECK(shop.Restore("el").index() == 0);
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kWrong));
  GPS_CHECK(draft.Write() && !draft.stuck() && draft.Broken().empty());
  GPS_CHECK_EQ(shop.Script("el").script, std::string(kMine));
  return gps::testing::Finish("draft_test");
}
