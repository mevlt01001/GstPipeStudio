// everyday_test.cc – the everyday elements: each once, in plain words, and
// only what is installed.
// SPDX-License-Identifier: MIT
#include "model/everyday/everyday.h"

#include <cstdio>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"
#include "testing/check.h"

using gps::model::FactoryEntry;

namespace {

std::vector<FactoryEntry> Installed() {
  std::vector<FactoryEntry> all;
  const auto add = [&all](const char* name, const char* about) {
    FactoryEntry f;
    f.factory = name;
    f.long_name = about;
    all.push_back(f);
  };
  add("camerabin", "Camera Bin");  // as they come: by name
  add("filesink", "File Sink");
  add("filesrc", "File Source");
  add("rtspsrc", "RTSP packet receiver");
  add("v4l2src", "Video (video4linux2) Source");
  add("videoscale", "Video scaler");
  return all;
}

}  // namespace

int main() {
  std::puts("-- each is there once, and says something short");
  std::set<std::string_view> names;
  for (const auto& group : gps::model::EverydayGroups()) {
    GPS_CHECK(!group.title.empty() && !group.elements.empty());
    for (const gps::model::Everyday& e : group.elements) {
      GPS_CHECK(names.insert(e.factory).second);
      GPS_CHECK(!e.words.empty() && e.words.size() < 60);
      GPS_CHECK(gps::model::EverydayOf(e.factory) == &e);
    }
  }
  GPS_CHECK(gps::model::EverydayOf("camerabin") == nullptr);

  std::puts("-- only what is installed, in a pipeline's order");
  const std::vector<FactoryEntry> all = Installed();
  const auto groups = gps::model::EverydayAmong(all);
  GPS_CHECK_EQ(groups.size(), 3U);
  GPS_CHECK_EQ(groups[0].title, "Where it begins");
  GPS_CHECK_EQ(groups[0].factories.size(), 3U);
  GPS_CHECK_EQ(groups[0].factories[0]->factory, "v4l2src");
  GPS_CHECK_EQ(groups[2].title, "Where it ends");

  std::puts("-- before the others, in the same order");
  std::vector<std::string> next{"camerabin", "filesink", "aasink", "queue"};
  gps::model::EverydayFirst(next);
  GPS_CHECK(next == (std::vector<std::string>{"queue", "filesink", "camerabin",
                                              "aasink"}));
  GPS_CHECK_EQ(gps::model::WhatItDoes(all[4]), "A camera on this computer");
  GPS_CHECK_EQ(gps::model::WhatItDoes(all[0]), "Camera Bin");
  return gps::testing::Finish("everyday_test");
}
