// local_test.cc – the engine contract (engine/api/tests/contract.h) on the
// engine in this process.
// SPDX-License-Identifier: MIT
#include "engine/local/local.h"

#include <unistd.h>

#include <string>

#include <gst/gst.h>

#include "engine/api/tests/contract.h"
#include "os/files/files.h"
#include "testing/check.h"

int main(int argc, char** argv) {
  const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-v3-local-" +
                          std::to_string(getpid());
  gps::contract::prepare(tmp);
  gst_init(&argc, &argv);
  gps::engine::LocalEngine e;
  gps::contract::EngineContract(e, tmp);
  gps::os::remove(tmp);
  return gps::testing::finish("local_test");
}
