// policy_test.cpp – the run verdicts and limits.
#include "engine/policy/policy.h"
#include "testing/check.h"

using namespace gps::engine;

int main() {
    CHECK(!policy::timeoutInRange(0));
    CHECK(!policy::timeoutInRange(-5));
    CHECK(policy::timeoutInRange(1));
    CHECK(policy::timeoutInRange(policy::kMaxTimeoutMs));
    CHECK(!policy::timeoutInRange(policy::kMaxTimeoutMs + 1));
    CHECK(!policy::verdict(false, false));
    CHECK(*policy::verdict(true, true) == RunResult::End::Error);
    CHECK(*policy::verdict(false, true) == RunResult::End::Refused);
    return gps::testing::finish("policy_test");
}
