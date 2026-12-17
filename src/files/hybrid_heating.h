#ifndef HYBRID_HEATING_H
#define HYBRID_HEATING_H
#include <stdbool.h>
#include <stdint.h>

#define HYBRID_HEATING_DELAY_DEFAULT_MINUTES 60
#define HYBRID_HEATING_DELAY_MAX_MINUTES 120
#define HYBRID_HEATING_REPORT_MAGIC 18521
#define HYBRID_HEATING_REPORT_WORDS 4

typedef enum {
    HYBRID_DISABLED, HYBRID_IDLE, HYBRID_TIMING, HYBRID_ASSISTING,
    HYBRID_PAUSED, HYBRID_INVALID, HYBRID_BLOCKED
} HYBRID_HEATING_STATE;
typedef enum {
    HYBRID_REASON_DISABLED, HYBRID_REASON_WAITING_CYCLE, HYBRID_REASON_WAITING_TARGET,
    HYBRID_REASON_DELAY_ELAPSED, HYBRID_REASON_TARGET_REACHED, HYBRID_REASON_DIVERSION,
    HYBRID_REASON_BLOCKED, HYBRID_REASON_INVALID, HYBRID_REASON_MODE
} HYBRID_HEATING_REASON;
typedef struct {
    uint32_t nowSeconds, delaySeconds;
    int16_t temperatureDeciC, targetDeciC, restartDeciC;
    bool enabled, allowed, heatingSelected, heatingSide, valid;
} HYBRID_HEATING_INPUT;
typedef struct {
    uint32_t elapsedSeconds, lastSeconds;
    HYBRID_HEATING_STATE state;
    HYBRID_HEATING_REASON reason;
    bool initialized, cycle, assistanceLatched, request, previouslyEligible;
} HYBRID_HEATING_DATA;

void HYBRID_HEATING_Initialize(HYBRID_HEATING_DATA *);
void HYBRID_HEATING_Update(HYBRID_HEATING_DATA *, const HYBRID_HEATING_INPUT *);
// EEPROM stores minutes + 1; both erased FFFF and legacy zero default to 60.
uint16_t HYBRID_HEATING_DecodeDelay(uint16_t storedValue);
#endif
