// manifest_test.cc – what is written is what is read.
// SPDX-License-Identifier: MIT
#include "ship/manifest/manifest.h"

#include "testing/check.h"

using namespace gps::ship;

int main() {
  Manifest m;
  m.name = "demo";
  m.version = "1.2";
  m.description = "quotes \" and\nlines \\ and ü";
  m.params = {{"a", "v", "pattern", "snow", Param::Type::String},
              {"b", "v", "live", "true", Param::Type::Bool},
              {"c", "v", "n", "-1", Param::Type::Int64},
              {"d", "v", "x", "0.5", Param::Type::Double}};
  m.ports = {{"c_sink", "c", "sink", false,
              "video/x-raw, format=(string){ \"I420\", NV12 }"},
             {"f_src", "f", "src", true, "ANY"}};
  const auto back = manifestOf(toJson(m));
  CHECK(back);
  if (back) {
    CHECK_EQ(back->name, m.name);
    CHECK_EQ(back->version, m.version);
    CHECK_EQ(back->description, m.description);
    CHECK_EQ(back->params.size(), m.params.size());
    for (size_t i = 0; i < back->params.size() && i < m.params.size(); ++i) {
      const Param &got = back->params[i], &want = m.params[i];
      CHECK_EQ(got.name + "|" + got.element + "|" + got.property + "|" +
                   got.defaultValue + "|" + nameOf(got.type),
               want.name + "|" + want.element + "|" + want.property + "|" +
                   want.defaultValue + "|" + nameOf(want.type));
    }
    CHECK_EQ(back->ports.size(), m.ports.size());
    for (size_t i = 0; i < back->ports.size() && i < m.ports.size(); ++i) {
      const Port &got = back->ports[i], &want = m.ports[i];
      CHECK_EQ(
          got.name + "|" + got.element + "|" + got.pad + "|" + got.caps,
          want.name + "|" + want.element + "|" + want.pad + "|" + want.caps);
      CHECK_EQ(got.isSrc, want.isSrc);
    }
  }
  CHECK_EQ(std::string(nameOf(Param::Type::Int64)), std::string("int64"));
  for (const char* bad : {"", "nonsense", "[]", "{}", "{\"name\":7}"})
    CHECK(!manifestOf(bad));
  const auto bare = manifestOf("{\"name\":\"x\"}");
  CHECK(bare && bare->params.empty() && bare->ports.empty());
  return gps::testing::finish("manifest_test");
}
