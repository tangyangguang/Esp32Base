#pragma once

#include <stddef.h>
#include <stdint.h>

namespace esp32base_web {

template <typename Client>
auto setWebClientTimeoutSeconds(Client& client, uint32_t seconds, int)
    -> decltype(client.setConnectionTimeout(seconds), void()) {
    // New NetworkClient separates socket timeout and Stream timeout, both in ms.
    client.setConnectionTimeout(seconds * 1000UL);
    client.setTimeout(seconds * 1000UL);
}

template <typename Client>
void setWebClientTimeoutSeconds(Client& client, uint32_t seconds, long) {
    // Older WiFiClient sets socket and Stream timeout together, in seconds.
    client.setTimeout(seconds);
}

// Reads only bytes already available; the elapsed budget applies to the whole body.
template <typename Client, typename Clock, typename Idle>
size_t readWebRequestBody(Client& client, uint8_t* buffer, size_t length, uint32_t timeoutMs,
                          Clock now, Idle idle) {
    const uint32_t started = now();
    size_t received = 0;
    while (received < length && static_cast<uint32_t>(now() - started) < timeoutMs) {
        const int available = client.available();
        if (available <= 0) {
            if (!client.connected()) break;
            idle();
            continue;
        }
        const size_t remaining = length - received;
        const size_t chunk = static_cast<size_t>(available) < remaining
                                 ? static_cast<size_t>(available) : remaining;
        const int count = client.read(buffer + received, chunk);
        if (count <= 0) break;
        received += static_cast<size_t>(count);
    }
    return received;
}

} // namespace esp32base_web
