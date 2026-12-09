// local_test.cpp – the engine contract (engine/api/tests/contract.h) on the engine in this process.
#include <unistd.h>

#include <gst/gst.h>

#include "engine/api/tests/contract.h"
#include "engine/local/local.h"

int main(int argc, char** argv) {
    gst_init(&argc, &argv);
    const std::string tmp = std::string(g_get_tmp_dir()) + "/gps-v3-local-" + std::to_string(getpid());
    g_mkdir_with_parents(tmp.c_str(), 0700);
    gps::engine::LocalEngine e;
    gps::contract::engineContract(e, tmp);
    rmdir(tmp.c_str());
    return gps::testing::finish("local_test");
}
