// documenttiming.h – the timings one document's validation uses (delays and timeouts); the studio reads them from the
// environment.
#pragma once

struct DocumentTiming {
    int validationDebounceMs = 35;
    int validationTimeoutMs = 600000;
    int backupDelayMs = 1000;

};
