#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace esp32base_internal {
using PreLifecycleHook = void (*)();
bool registerPreRestartHook(PreLifecycleHook hook);
bool registerPreSleepHook(PreLifecycleHook hook);
void runPreSleepHooks();
uint32_t persistentBootCount();
}

class Esp32BaseSystem {
public:
    static bool begin();
    static bool isReady();

    static uint32_t freeHeap();
    static uint32_t minFreeHeap();
    static uint32_t totalHeap();
    static uint32_t flashSize();
    static uint32_t uptimeMs();
    static uint64_t uptimeMs64();
    static uint32_t bootCount();

    static const char* resetReason();
    static const char* resetReasonText();
    static const char* wakeReason();
    static const char* wakeReasonText();

    static void restart(const char* reason);

    static bool appendRestartLog(const char* reason);
    static uint8_t restartLogCount();
};
