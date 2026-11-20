#include "Esp32BaseSystem.h"

#include "Esp32BaseConfig.h"
#include "Esp32BaseLog.h"
#include "Esp32BaseResetReason.h"
#include "Esp32BaseUtil.h"
#include "internal/Esp32BaseConfigInternal.h"

#include <Preferences.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <esp_sleep.h>

namespace {
bool g_ready = false;
uint32_t g_bootCount = 0;
bool g_bootCountPersisted = false;
int32_t g_restartLogSequence = 0;

constexpr uint8_t RESTART_LOG_CAPACITY = 4;
constexpr uint8_t LIFECYCLE_HOOK_CAPACITY = 4;
esp32base_internal::PreLifecycleHook g_preRestartHooks[LIFECYCLE_HOOK_CAPACITY] = {};
esp32base_internal::PreLifecycleHook g_preSleepHooks[LIFECYCLE_HOOK_CAPACITY] = {};

bool registerLifecycleHook(esp32base_internal::PreLifecycleHook* hooks,
                           esp32base_internal::PreLifecycleHook hook) {
    if (!hook) {
        return false;
    }
    for (uint8_t i = 0; i < LIFECYCLE_HOOK_CAPACITY; ++i) {
        if (hooks[i] == hook) {
            return true;
        }
    }
    for (uint8_t i = 0; i < LIFECYCLE_HOOK_CAPACITY; ++i) {
        if (!hooks[i]) {
            hooks[i] = hook;
            return true;
        }
    }
    return false;
}

void runLifecycleHooks(esp32base_internal::PreLifecycleHook* hooks) {
    for (uint8_t i = 0; i < LIFECYCLE_HOOK_CAPACITY; ++i) {
        if (hooks[i]) {
            hooks[i]();
        }
    }
}

void runPreRestartHooks() {
    runLifecycleHooks(g_preRestartHooks);
}

bool shouldIncrementBootCount(esp_reset_reason_t resetReason) {
    return resetReason != ESP_RST_DEEPSLEEP;
}
}

bool Esp32BaseSystem::begin() {
    uint32_t previousBootCount = 0;
    const auto readResult = esp32base_internal::readConfigUInt32("eb_sys", "boot_cnt", previousBootCount);
    g_bootCount = 0;
    g_bootCountPersisted = false;
    if (readResult == esp32base_internal::ConfigUInt32ReadResult::Error) {
        ESP32BASE_LOG_W("system", "boot_count read failed");
    } else {
        g_bootCount = previousBootCount;
        if (!shouldIncrementBootCount(esp_reset_reason())) {
            g_bootCountPersisted = previousBootCount != 0;
        } else if (previousBootCount < UINT32_MAX) {
            ++g_bootCount;
            Preferences prefs;
            if (prefs.begin("eb_sys", false)) {
                g_bootCountPersisted = prefs.putUInt("boot_cnt", g_bootCount) > 0;
                prefs.end();
            }
            if (!g_bootCountPersisted) ESP32BASE_LOG_W("system", "boot_count save failed");
        }
    }
    const int32_t persistedSequence = Esp32BaseConfig::getInt("eb_sys", "rst_cnt", 0);
    g_restartLogSequence = persistedSequence > 0 ? persistedSequence : 0;
    g_ready = true;
    return true;
}

bool Esp32BaseSystem::isReady() {
    return g_ready;
}

uint32_t Esp32BaseSystem::freeHeap() {
    return ESP.getFreeHeap();
}

uint32_t Esp32BaseSystem::minFreeHeap() {
#if defined(ESP_ARDUINO_VERSION_MAJOR)
    return ESP.getMinFreeHeap();
#else
    return ESP.getFreeHeap();
#endif
}

uint32_t Esp32BaseSystem::totalHeap() {
#if defined(ESP_ARDUINO_VERSION_MAJOR)
    return ESP.getHeapSize();
#else
    return 0;
#endif
}

uint32_t Esp32BaseSystem::flashSize() {
    return ESP.getFlashChipSize();
}

uint32_t Esp32BaseSystem::uptimeMs() {
    return millis();
}

uint64_t Esp32BaseSystem::uptimeMs64() {
    const int64_t uptimeUs = esp_timer_get_time();
    return uptimeUs > 0 ? static_cast<uint64_t>(uptimeUs) / 1000ULL : 0;
}

uint32_t Esp32BaseSystem::bootCount() {
    return g_bootCount;
}

const char* Esp32BaseSystem::resetReason() {
    return esp32base_internal::resetReasonName(esp_reset_reason());
}

const char* Esp32BaseSystem::resetReasonText() {
    return esp32base_internal::resetReasonText(esp_reset_reason());
}

const char* Esp32BaseSystem::wakeReason() {
    return esp32base_internal::wakeReasonName(esp_sleep_get_wakeup_cause());
}

const char* Esp32BaseSystem::wakeReasonText() {
    return esp32base_internal::wakeReasonText(esp_sleep_get_wakeup_cause());
}

void Esp32BaseSystem::restart(const char* reason) {
    appendRestartLog(reason ? reason : "restart");
    Esp32BaseConfig::flushAll();
    ESP32BASE_LOG_W("system", "restart: %s", reason ? reason : "");
    runPreRestartHooks();
    delay(50);
    ESP.restart();
}

namespace esp32base_internal {

uint32_t persistentBootCount() {
    return g_bootCountPersisted ? g_bootCount : 0;
}

bool registerPreRestartHook(PreLifecycleHook hook) {
    return registerLifecycleHook(g_preRestartHooks, hook);
}

bool registerPreSleepHook(PreLifecycleHook hook) {
    return registerLifecycleHook(g_preSleepHooks, hook);
}

void runPreSleepHooks() {
    runLifecycleHooks(g_preSleepHooks);
}

} // namespace esp32base_internal

bool Esp32BaseSystem::appendRestartLog(const char* reason) {
    char reasonCopy[64];
    esp32base_internal::copySafe(reasonCopy, sizeof(reasonCopy), reason ? reason : "restart");

    // INT32_MAX ends at slot 3. Resume at slot 0 while keeping the public count saturated.
    const int32_t nextSequence = g_restartLogSequence < INT32_MAX ? g_restartLogSequence + 1 : 256;
    const uint8_t index = static_cast<uint8_t>(nextSequence % RESTART_LOG_CAPACITY);
    char key[15];
    snprintf(key, sizeof(key), "restart_%u", static_cast<unsigned>(index));

    if (!Esp32BaseConfig::setStr("eb_sys", key, reasonCopy) ||
        !Esp32BaseConfig::setInt("eb_sys", "rst_cnt", nextSequence)) {
        return false;
    }
    g_restartLogSequence = nextSequence;
    return true;
}

uint8_t Esp32BaseSystem::restartLogCount() {
    return g_restartLogSequence < 255 ? static_cast<uint8_t>(g_restartLogSequence) : 255;
}
