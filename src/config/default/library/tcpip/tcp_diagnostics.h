/* Tulip read-only TCP diagnostics. Local Harmony addition; no ABI change to
 * TCP_SOCKET_INFO and no socket options/timers modified. Main-loop use only. */
#ifndef TULIP_TCP_DIAGNOSTICS_H
#define TULIP_TCP_DIAGNOSTICS_H
#include <stdbool.h>
#include <stdint.h>
#include "tcp.h"
typedef struct {
    uint16_t unsent, unacknowledged, remoteWindow;
    uint8_t retries;
    bool retryTimerEnabled, autoTimerEnabled;
    uint32_t nowTicks, retryAt, autoAt, tickFrequency;
} TCPIP_TCP_DIAGNOSTICS;
bool TCPIP_TCP_DiagnosticsGet(TCP_SOCKET socket, TCPIP_TCP_DIAGNOSTICS *out);
#endif
