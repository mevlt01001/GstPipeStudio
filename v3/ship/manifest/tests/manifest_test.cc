// manifest_test.cc – what is written is what is read.
// SPDX-License-Identifier: MIT
#include "ship/manifest/manifest.h"

#include <cstddef>

#include "testing/check.h"

using gps::ship::Manifest;
using gps::ship::ManifestOf;
using gps::ship::NameOf;
using gps::ship::Param;
using gps::ship::Port;
using gps::ship::ToJson;

int main() {
  Manifest m;
  m.name = "demo";
  m.version = "1.2";
  m.description = "quotes \" and\nlines \\ and ü";
  m.params = {{"a", "v", "pattern", "snow", Param::Type::kString},
              {"b", "v", "live", "true", Param::Type::kBool},
              {"c", "v", "n", "-1", Param::Type::kInt64},
              {"d", "v", "x", "0.5", Param::Type::kDouble}};
  m.ports = {{"c_sink", "c", "sink", false,
              "video/x-raw, format=(string){ \"I420\", NV12 }"},
             {"f_src", "f", "src", true, "ANY"}};
  const auto back = ManifestOf(ToJson(m));
  GPS_CHECK(back);
  if (back) {
    GPS_CHECK_EQ(back->name, m.name);
    GPS_CHECK_EQ(back->version, m.version);
    GPS_CHECK_EQ(back->description, m.description);
    GPS_CHECK_EQ(back->params.size(), m.params.size());
    for (size_t i = 0; i < back->params.size() && i < m.params.size(); ++i) {
      const Param &got = back->params[i], &want = m.params[i];
      GPS_CHECK_EQ(got.name + "|" + got.element + "|" + got.property + "|" +
                       got.default_value + "|" + NameOf(got.type),
                   want.name + "|" + want.element + "|" + want.property + "|" +
                       want.default_value + "|" + NameOf(want.type));
    }
    GPS_CHECK_EQ(back->ports.size(), m.ports.size());
    for (size_t i = 0; i < back->ports.size() && i < m.ports.size(); ++i) {
      const Port &got = back->ports[i], &want = m.ports[i];
      GPS_CHECK_EQ(
          got.name + "|" + got.element + "|" + got.pad + "|" + got.caps,
          want.name + "|" + want.element + "|" + want.pad + "|" + want.caps);
      GPS_CHECK_EQ(got.is_src, want.is_src);
    }
  }
  GPS_CHECK_EQ(std::string(NameOf(Param::Type::kInt64)), std::string("int64"));
  for (const char* bad : {"", "nonsense", "[]", "{}", "{\"name\":7}"}) {
    GPS_CHECK(!ManifestOf(bad));
  }
  const auto bare = ManifestOf("{\"name\":\"x\"}");
  GPS_CHECK(bare && bare->params.empty() && bare->ports.empty());
  return gps::testing::finish("manifest_test");
}
