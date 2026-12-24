// examples_test.cc – the words of an example, and those of the real ones.
// SPDX-License-Identifier: MIT
#include "doc/examples/examples.h"

#include <cstdio>
#include <string>
#include <vector>

#include "testing/check.h"

using gps::doc::Example;
using gps::doc::ExampleOf;

int main() {
  std::puts("-- its title, its words, its parameters");
  Example e = ExampleOf("/x/camera.conf",
                        "# Watch a camera\n#\n# Takes its video\r\n# and "
                        "shows it: at once.\n#\n# address: where it is\n"
                        "# latency: how long: in milliseconds\n\n"
                        "[gstpipestudio]\n# not: this\n");
  GPS_CHECK_EQ(e.path, "/x/camera.conf");
  GPS_CHECK_EQ(e.title, "Watch a camera");
  GPS_CHECK_EQ(e.words, "Takes its video and shows it: at once.");
  GPS_CHECK_EQ(e.parameters.size(), 2u);
  GPS_CHECK_EQ(e.parameters[0].name + "=" + e.parameters[0].what,
               "address=where it is");
  GPS_CHECK_EQ(e.parameters[1].name + "=" + e.parameters[1].what,
               "latency=how long: in milliseconds");

  std::puts("-- one that says nothing has its file's name");
  e = ExampleOf("/x/live.conf", "[gstpipestudio]\nversion=1\n");
  GPS_CHECK_EQ(e.title, "live");
  GPS_CHECK(e.words.empty() && e.parameters.empty());
  GPS_CHECK_EQ(ExampleOf("/x/a.conf", "").title, "a");
  GPS_CHECK_EQ(ExampleOf("/x/a.conf", "# T").title, "T");

  std::puts("-- a folder's, by title; no folder, none");
  const std::vector<Example> all =
      gps::doc::Examples(std::string(GPS_REPO_ROOT) + "/examples");
  GPS_CHECK(all.size() >= 10);
  for (std::size_t i = 0; i < all.size(); ++i) {
    GPS_CHECK(!all[i].words.empty());
    GPS_CHECK(i == 0 || all[i - 1].title < all[i].title);
  }
  GPS_CHECK(gps::doc::Examples("/nonexistent").empty());
  return gps::testing::Finish("examples_test");
}
