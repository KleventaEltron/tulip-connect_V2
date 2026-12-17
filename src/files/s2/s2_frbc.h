#ifndef S2_FRBC_H
#define S2_FRBC_H
#include <stdbool.h>
#include <stdint.h>
/* Read-only thermal shadow model, not an executable S2 control profile.
 * One heating-water buffer represents the cascade; no per-slave multiplication. */
#define S2_FRBC_SAMPLE_MAX_AGE_MS 30000u
typedef struct {
    uint32_t volumeLitres;
    int16_t minimumDeciC,maximumDeciC;
} S2_FRBC_CONFIG;
typedef enum {
    S2_FRBC_UNCONFIGURED=0,S2_FRBC_INVALID_CONFIG,S2_FRBC_NO_SAMPLE,
    S2_FRBC_SENSOR_INVALID,S2_FRBC_STALE,S2_FRBC_READY,S2_FRBC_BAND_UNAVAILABLE
} S2_FRBC_STATE;
typedef struct {
    S2_FRBC_CONFIG config;
    bool sampled,sensorValid,bandUnavailable;
    uint32_t thermalOutputW;
    int16_t temperatureDeciC;
    uint32_t observedMs;
} S2_FRBC_MODEL;
typedef struct {
    S2_FRBC_STATE state;
    bool temperatureAvailable,storageAvailable,belowMinimum,aboveMaximum;
    int16_t temperatureDeciC,minimumDeciC,maximumDeciC;
    bool bandAvailable;
    uint32_t ageMs,capacityWh,storedWh,headroomWh,thermalOutputW,estimatedFillSeconds;
    bool fillTimeAvailable;
    uint16_t fillPermille;
} S2_FRBC_SNAPSHOT;
void S2_FRBC_Initialize(S2_FRBC_MODEL *,const S2_FRBC_CONFIG *);
void S2_FRBC_SetInstallation(S2_FRBC_MODEL *,uint32_t litres,uint32_t estimatedThermalW);
/* Updates calculation bounds only; does not refresh temperature freshness. */
void S2_FRBC_SetHeatingBand(S2_FRBC_MODEL *,int16_t minimumDeciC,int16_t maximumDeciC,bool available);
/* Called only after an actual completed temperature conversion; unchanged
 * temperatures are fresh samples too. Never use periodic cache reads as samples. */
void S2_FRBC_Observe(S2_FRBC_MODEL *,int16_t temperatureDeciC,bool sensorValid,uint32_t nowMs);
S2_FRBC_SNAPSHOT S2_FRBC_GetSnapshot(const S2_FRBC_MODEL *,uint32_t nowMs);
#endif
