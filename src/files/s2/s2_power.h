#ifndef S2_POWER_H
#define S2_POWER_H
#include <stdbool.h>
#include <stdint.h>
#define S2_POWER_MAX_AGE_MS 120000u
#define S2_POWER_PUBLISH_MS 30000u
typedef enum { S2_POWER_UNAVAILABLE=0,S2_POWER_VALID,S2_POWER_STALE,
    S2_POWER_PHASE_UNSUPPORTED,S2_POWER_INVALID,S2_POWER_TIME_UNAVAILABLE } S2_POWER_STATE;
typedef struct {
    uint32_t deciwatts,observedMs,observedUtc,revision;
    S2_POWER_STATE state;
} S2_POWER;
void S2_POWER_Initialize(S2_POWER *);
/* Completed existing master outdoor-unit register snapshot. Voltage in 0.1 V;
 * high/low input-power words combine to unsigned 0.1 W. No IO or allocation. */
void S2_POWER_Observe(S2_POWER *,unsigned configuredPhases,uint16_t phaseA,uint16_t phaseB,uint16_t phaseC,
    uint16_t high,uint16_t low,uint32_t nowMs,uint32_t utcSeconds);
S2_POWER_STATE S2_POWER_GetState(const S2_POWER *,uint32_t nowMs);
#endif
