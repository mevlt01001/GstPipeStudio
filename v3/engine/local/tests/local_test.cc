// local_test.cc – the engine contract (engine/api/tests/contract.h) on the
// engine in this process.
// SPDX-License-Identifier: MIT
#include "engine/local/local.h"

#include <unistd.h>

#include <filesystem>

#include <gst/gst.h>

#include "engine/api/tests/contract.h"

int main(int argc, char** argv) {
  const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-v3-local-" +
                          std::to_string(getpid());
  gps::contract::prepare(tmp);
  gst_init(&argc, &argv);
  gps::engine::LocalEngine e;
  gps::contract::EngineContract(e, tmp);
  std::filesystem::remove_all(tmp);
  return gps::testing::finish("local_test");
}
