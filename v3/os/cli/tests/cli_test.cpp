// cli_test.cpp – a stop signal is a request, not an end (the JSON line and fd redirection are tested on the gates).
#include <signal.h>

#include "os/cli/cli.h"
#include "testing/check.h"

int main() {
    gps::os::catchStopSignals(60'000);
    CHECK(!gps::os::stopRequested());
    raise(SIGTERM);
    CHECK(gps::os::stopRequested());  // still alive: the forced end is a minute away
    return gps::testing::finish("cli_test");
}
