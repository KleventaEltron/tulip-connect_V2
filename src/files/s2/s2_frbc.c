#include "s2_frbc.h"
#include <string.h>
void S2_FRBC_Initialize(S2_FRBC_MODEL *m,const S2_FRBC_CONFIG *config) {
    if(!m)return;
    memset(m,0,sizeof(*m));
    if(config)m->config=*config;
}
void S2_FRBC_SetInstallation(S2_FRBC_MODEL *m,uint32_t litres,uint32_t watts) {
    if(m) {m->config.volumeLitres=litres;m->thermalOutputW=watts;}
}
void S2_FRBC_SetHeatingBand(S2_FRBC_MODEL *m,int16_t minimum,int16_t maximum,bool available) {
    if(!m)return;
    m->bandUnavailable=!available;
    m->config.minimumDeciC=available?minimum:0;
    m->config.maximumDeciC=available?maximum:0;
}
void S2_FRBC_Observe(S2_FRBC_MODEL *m,int16_t temperature,bool valid,uint32_t now) {
    if(!m)return;
    m->sampled=true;m->temperatureDeciC=temperature;m->observedMs=now;
    m->sensorValid=valid && temperature>=-400 && temperature<=999;
}
/* Water approximation: density 1 kg/L, specific heat 4186 J/(kg K).
 * Deci-C to kelvin and joules to Wh: denominator 10*3600. Round once. */
static uint32_t energy(uint32_t litres,uint32_t deltaDeciC) {
    return (uint32_t)(((uint64_t)litres*4186u*deltaDeciC+18000u)/36000u);
}
S2_FRBC_SNAPSHOT S2_FRBC_GetSnapshot(const S2_FRBC_MODEL *m,uint32_t now) {
    S2_FRBC_SNAPSHOT s={0};int32_t delta,usable;
    if(!m)return s;
    s.thermalOutputW=m->thermalOutputW;
    s.temperatureDeciC=m->temperatureDeciC;
    s.minimumDeciC=m->config.minimumDeciC;s.maximumDeciC=m->config.maximumDeciC;
    s.bandAvailable=!m->bandUnavailable && s.minimumDeciC>=0 &&
        s.maximumDeciC<=950 && s.maximumDeciC>s.minimumDeciC;
    s.ageMs=m->sampled?(uint32_t)(now-m->observedMs):0;
    s.temperatureAvailable=m->sampled && m->sensorValid && s.ageMs<S2_FRBC_SAMPLE_MAX_AGE_MS;
    if(!m->config.volumeLitres) {s.state=S2_FRBC_UNCONFIGURED;return s;}
    if(m->bandUnavailable) {s.state=S2_FRBC_BAND_UNAVAILABLE;return s;}
    if(m->config.volumeLitres>100000u || m->config.minimumDeciC<0 ||
       m->config.maximumDeciC>950 || m->config.maximumDeciC<=m->config.minimumDeciC) {
        s.state=S2_FRBC_INVALID_CONFIG;return s;
    }
    if(!m->sampled) {s.state=S2_FRBC_NO_SAMPLE;return s;}
    if(!m->sensorValid) {s.state=S2_FRBC_SENSOR_INVALID;return s;}
    if(s.ageMs>=S2_FRBC_SAMPLE_MAX_AGE_MS) {s.state=S2_FRBC_STALE;return s;}
    s.state=S2_FRBC_READY;s.storageAvailable=true;
    delta=(int32_t)m->config.maximumDeciC-m->config.minimumDeciC;
    usable=(int32_t)m->temperatureDeciC-m->config.minimumDeciC;
    s.belowMinimum=usable<0;s.aboveMaximum=usable>delta;
    if(usable<0)usable=0;
    if(usable>delta)usable=delta;
    s.capacityWh=energy(m->config.volumeLitres,(uint32_t)delta);
    s.storedWh=energy(m->config.volumeLitres,(uint32_t)usable);
    s.headroomWh=s.capacityWh-s.storedWh;
    s.fillPermille=(uint16_t)((usable*1000+delta/2)/delta);
    if(m->thermalOutputW) {
        s.fillTimeAvailable=true;
        s.estimatedFillSeconds=(uint32_t)(((uint64_t)s.headroomWh*3600u+m->thermalOutputW-1u)/m->thermalOutputW);
    }
    return s;
}
