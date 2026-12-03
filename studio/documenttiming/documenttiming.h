// documenttiming.h – the timings one document's validation uses (delays and timeouts), read from the environment.
#pragma once

struct DocumentTiming {
    int validationDebounceMs = 35;
    int validationTimeoutMs = 600000;
    int backupDelayMs = 1000;

    static DocumentTiming fromEnvironment();
};
