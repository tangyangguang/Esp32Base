#include "../Esp32BaseProfile.h"

#if ESP32BASE_ENABLE_TIME

#include "Esp32BaseTime.h"
#include "internal/Esp32BaseTimeInternal.h"
#include "../core/Esp32BaseLog.h"
#include "../core/Esp32BaseSystem.h"

#include <esp_timer.h>
#if !defined(ESP32BASE_TIME_NATIVE_TEST)
#include <esp_attr.h>
#include <esp_system.h>
#endif
#include <limits.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

namespace {
bool g_bootSessionReady = false;
uint32_t g_bootId = 0;
uint32_t g_bootStartEpochSec = 0;
Esp32BaseTime::Source g_source = Esp32BaseTime::SOURCE_UPTIME;
Esp32BaseTime::TimeSyncCallback g_callback = nullptr;

constexpr uint32_t kDeepSleepBootIdBit = 1UL << 31;
constexpr uint32_t kWakeSequenceBits = 20;
constexpr uint32_t kMaxWakeSequence = (1UL << kWakeSequenceBits) - 1U;
constexpr uint32_t kMaxDeepSleepBootCount = (kDeepSleepBootIdBit - 1U) >> kWakeSequenceBits;

struct RetainedTimeSession {
    uint32_t bootCount;
    uint32_t wakeSequence;
};

#if defined(ESP32BASE_TIME_NATIVE_TEST)
RetainedTimeSession g_retainedTimeSession = {};
uint32_t g_nativePersistentBootCount = 1;
bool g_nativeDeepSleepWake = false;
#else
RTC_DATA_ATTR RetainedTimeSession g_retainedTimeSession = {};
#endif

uint32_t timeBootId(uint32_t bootCount, bool deepSleepWake) {
    if (!deepSleepWake) {
        g_retainedTimeSession = {bootCount, 0};
        // Preserve existing cold-boot IDs in the lower half of the ID space.
        return bootCount > 0 && bootCount < kDeepSleepBootIdBit
                   ? bootCount : Esp32BaseTime::UNKNOWN_BOOT_ID;
    }
    if (bootCount == 0 || bootCount > kMaxDeepSleepBootCount ||
        g_retainedTimeSession.bootCount != bootCount ||
        g_retainedTimeSession.wakeSequence >= kMaxWakeSequence) {
        return Esp32BaseTime::UNKNOWN_BOOT_ID;
    }
    ++g_retainedTimeSession.wakeSequence;
    return kDeepSleepBootIdBit | (bootCount << kWakeSequenceBits) |
           g_retainedTimeSession.wakeSequence;
}

uint32_t timeCurrentUptimeSec() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000000LL);
}

bool timeTrustedEpoch(uint32_t epochSec) {
    return epochSec >= ESP32BASE_TIME_SYNC_MIN_EPOCH;
}

#if defined(ESP32BASE_TIME_NATIVE_TEST)
uint32_t g_lastSystemEpoch = 0;
uint32_t g_systemEpochSetAtUptime = 0;
#endif

void timeSetSystemEpoch(uint32_t epochSec) {
#if defined(ESP32BASE_TIME_NATIVE_TEST)
    g_lastSystemEpoch = epochSec;
    g_systemEpochSetAtUptime = timeCurrentUptimeSec();
#else
    struct timeval tv = {};
    tv.tv_sec = static_cast<time_t>(epochSec);
    settimeofday(&tv, nullptr);
#endif
}

bool timeAcceptEpoch(Esp32BaseTime::Source source, uint32_t epochSec) {
    if (!timeTrustedEpoch(epochSec)) {
        return false;
    }
    if (source == Esp32BaseTime::SOURCE_RTC && g_source == Esp32BaseTime::SOURCE_NTP) {
        return true;
    }
    Esp32BaseTime::initBootSession();
    const uint32_t uptimeSec = timeCurrentUptimeSec();
    g_bootStartEpochSec = epochSec >= uptimeSec ? epochSec - uptimeSec : 0;
    if (g_bootStartEpochSec == 0) {
        return false;
    }
    const Esp32BaseTime::Source oldSource = g_source;
    g_source = source;
    timeSetSystemEpoch(epochSec);
    Esp32BaseLog::setTimeProvider(Esp32BaseTime::logTimeString);
    if (g_callback && oldSource != g_source) {
        g_callback(Esp32BaseTime::snapshot());
    }
    return true;
}
}

bool Esp32BaseTime::initBootSession() {
    if (g_bootSessionReady) {
        return true;
    }
#if defined(ESP32BASE_TIME_NATIVE_TEST)
    g_bootId = timeBootId(g_nativePersistentBootCount, g_nativeDeepSleepWake);
#else
    g_bootId = timeBootId(esp32base_internal::persistentBootCount(),
                          esp_reset_reason() == ESP_RST_DEEPSLEEP);
#endif
    g_bootSessionReady = true;
    ESP32BASE_LOG_I("time", "time_boot_session boot_id=%lu source=%s",
                    static_cast<unsigned long>(g_bootId),
                    g_bootId == UNKNOWN_BOOT_ID ? "unknown" : "boot_session");
    return true;
}

Esp32BaseTime::Snapshot Esp32BaseTime::snapshot() {
    Snapshot value = {};
    value.source = g_source;
    value.uptimeSec = timeCurrentUptimeSec();
    value.bootId = g_bootId ? g_bootId : UNKNOWN_BOOT_ID;
    // UTC follows the system clock, including subsequent SNTP corrections.
    // Uptime remains monotonic and is never derived from wall-clock time.
#if defined(ESP32BASE_TIME_NATIVE_TEST)
    const uint64_t now = static_cast<uint64_t>(g_lastSystemEpoch) +
                         value.uptimeSec - g_systemEpochSetAtUptime;
#else
    const time_t now = time(nullptr);
#endif
    value.synced = g_source != SOURCE_UPTIME &&
                   now >= ESP32BASE_TIME_SYNC_MIN_EPOCH &&
                   static_cast<uint64_t>(now) <= UINT32_MAX &&
                   static_cast<uint64_t>(now) > value.uptimeSec;
    value.epochSec = value.synced ? static_cast<uint32_t>(now) : 0;
    value.bootStartEpochSec = value.synced ? value.epochSec - value.uptimeSec : 0;
    return value;
}

bool Esp32BaseTime::isRealTime() {
    return snapshot().synced;
}

bool Esp32BaseTime::formatEpoch(uint32_t epochSec, char* out, size_t len, const char* fmt) {
    if (!out || len == 0) {
        return false;
    }
    if (!timeTrustedEpoch(epochSec)) {
        out[0] = '\0';
        return false;
    }
    const int64_t adjusted = static_cast<int64_t>(epochSec) +
                             static_cast<int64_t>(ESP32BASE_NTP_GMT_OFFSET_SEC) +
                             static_cast<int64_t>(ESP32BASE_NTP_DAYLIGHT_OFFSET_SEC);
    if (adjusted < 0) {
        out[0] = '\0';
        return false;
    }
    const time_t raw = static_cast<time_t>(adjusted);
    struct tm tmValue;
    gmtime_r(&raw, &tmValue);
    if (strftime(out, len, fmt ? fmt : "%Y-%m-%d %H:%M:%S", &tmValue) == 0) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool Esp32BaseTime::formatTime(char* out, size_t len, const char* fmt) {
    if (!out || len == 0) {
        return false;
    }
    const Snapshot s = snapshot();
    if (!s.synced) {
        out[0] = '\0';
        return false;
    }
    return formatEpoch(s.epochSec, out, len, fmt);
}

bool Esp32BaseTime::resolveCurrentBootEvent(uint32_t bootId, uint32_t uptimeSec, uint32_t* epochSec) {
    if (!epochSec) {
        return false;
    }
    *epochSec = 0;
    const Snapshot s = snapshot();
    if (!s.synced || bootId == 0 || bootId == UNKNOWN_BOOT_ID || bootId != s.bootId || s.bootStartEpochSec == 0) {
        return false;
    }
    if (uptimeSec > UINT32_MAX - s.bootStartEpochSec) {
        return false;
    }
    *epochSec = s.bootStartEpochSec + uptimeSec;
    return timeTrustedEpoch(*epochSec);
}

void Esp32BaseTime::onTimeSynced(TimeSyncCallback callback) {
    g_callback = callback;
    if (g_callback && isRealTime()) {
        g_callback(snapshot());
    }
}

const char* Esp32BaseTime::sourceName(Source source) {
    switch (source) {
        case SOURCE_NTP: return "ntp";
        case SOURCE_RTC: return "rtc";
        case SOURCE_UPTIME:
        default: return "uptime";
    }
}

const char* Esp32BaseTime::logTimeString() {
    static char buf[24];
    if (!formatTime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S")) {
        snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(millis()));
    }
    return buf;
}

namespace esp32base_internal {
bool timeAcceptRtcEpoch(uint32_t epochSec) {
    return timeAcceptEpoch(Esp32BaseTime::SOURCE_RTC, epochSec);
}

bool timeAcceptNtpEpoch(uint32_t epochSec) {
    return timeAcceptEpoch(Esp32BaseTime::SOURCE_NTP, epochSec);
}

#if defined(ESP32BASE_TIME_NATIVE_TEST)
uint32_t timeNativeLastSystemEpoch() {
    return g_lastSystemEpoch;
}

void timeNativeReset(uint32_t persistentBootCount, bool deepSleepWake) {
    g_nativePersistentBootCount = persistentBootCount;
    g_nativeDeepSleepWake = deepSleepWake;
    g_bootSessionReady = false;
    g_bootId = 0;
    g_bootStartEpochSec = 0;
    g_source = Esp32BaseTime::SOURCE_UPTIME;
    g_callback = nullptr;
    g_lastSystemEpoch = 0;
    g_systemEpochSetAtUptime = 0;
}
#endif
}

#endif
