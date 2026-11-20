#pragma once

#include <stdint.h>

using gpio_num_t = int;
constexpr int ESP_OK = 0;

extern unsigned g_timerWakeCalls;
extern unsigned g_sleepCalls;
extern bool g_timerWakeRejected;

inline int esp_sleep_enable_timer_wakeup(uint64_t) {
    ++g_timerWakeCalls;
    return g_timerWakeRejected ? -1 : ESP_OK;
}

inline int esp_sleep_enable_ext0_wakeup(gpio_num_t, int) { return ESP_OK; }
inline void esp_deep_sleep_start() { ++g_sleepCalls; }

enum esp_sleep_wakeup_cause_t {
    ESP_SLEEP_WAKEUP_UNDEFINED,
    ESP_SLEEP_WAKEUP_EXT0,
    ESP_SLEEP_WAKEUP_EXT1,
    ESP_SLEEP_WAKEUP_TIMER,
    ESP_SLEEP_WAKEUP_TOUCHPAD,
    ESP_SLEEP_WAKEUP_ULP,
};

inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() {
    return ESP_SLEEP_WAKEUP_UNDEFINED;
}
