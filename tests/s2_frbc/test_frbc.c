#include "s2_frbc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
 S2_FRBC_MODEL m,before;
 S2_FRBC_CONFIG c={200,300,500};S2_FRBC_SNAPSHOT s;
 S2_FRBC_Initialize(&m,0);s=S2_FRBC_GetSnapshot(&m,0);
 assert(s.state==S2_FRBC_UNCONFIGURED&&!s.storageAvailable&&!s.temperatureAvailable);
 S2_FRBC_Observe(&m,400,true,10);s=S2_FRBC_GetSnapshot(&m,10);
 assert(s.state==S2_FRBC_UNCONFIGURED&&s.temperatureAvailable&&!s.storageAvailable);
 S2_FRBC_Initialize(&m,&c);assert(S2_FRBC_GetSnapshot(&m,0).state==S2_FRBC_NO_SAMPLE);
 S2_FRBC_Observe(&m,400,true,100);before=m;s=S2_FRBC_GetSnapshot(&m,100);
 assert(!memcmp(&m,&before,sizeof(m))); /* Reads never mutate the plant/model. */
 assert(s.state==S2_FRBC_READY&&s.storageAvailable&&s.temperatureAvailable);
 assert(s.capacityWh==4651&&s.storedWh==2326&&s.headroomWh==2325&&s.fillPermille==500);
 S2_FRBC_Observe(&m,300,true,100);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.storedWh==0&&s.fillPermille==0&&s.headroomWh==s.capacityWh&&!s.belowMinimum);
 S2_FRBC_Observe(&m,500,true,100);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.storedWh==s.capacityWh&&s.fillPermille==1000&&!s.aboveMaximum);
 S2_FRBC_Observe(&m,200,true,100);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.belowMinimum&&s.storedWh==0&&s.fillPermille==0);
 S2_FRBC_Observe(&m,600,true,100);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.aboveMaximum&&s.headroomWh==0&&s.fillPermille==1000);
 assert(S2_FRBC_GetSnapshot(&m,30099).state==S2_FRBC_READY);
 s=S2_FRBC_GetSnapshot(&m,30100);assert(s.state==S2_FRBC_STALE&&!s.storageAvailable&&!s.temperatureAvailable);
 S2_FRBC_Observe(&m,600,true,30100);assert(S2_FRBC_GetSnapshot(&m,30100).state==S2_FRBC_READY);
 S2_FRBC_Observe(&m,-9999,false,30101);s=S2_FRBC_GetSnapshot(&m,30101);
 assert(s.state==S2_FRBC_SENSOR_INVALID&&!s.storageAvailable&&!s.temperatureAvailable);
 S2_FRBC_Observe(&m,1000,true,0);assert(S2_FRBC_GetSnapshot(&m,0).state==S2_FRBC_SENSOR_INVALID);
 S2_FRBC_Observe(&m,400,true,0xfffffff0u);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.state==S2_FRBC_READY&&s.ageMs==116);
 c.maximumDeciC=300;S2_FRBC_Initialize(&m,&c);assert(S2_FRBC_GetSnapshot(&m,0).state==S2_FRBC_INVALID_CONFIG);
 c.maximumDeciC=951;S2_FRBC_Initialize(&m,&c);assert(S2_FRBC_GetSnapshot(&m,0).state==S2_FRBC_INVALID_CONFIG);
 c.maximumDeciC=950;c.minimumDeciC=0;c.volumeLitres=100001;S2_FRBC_Initialize(&m,&c);
 assert(S2_FRBC_GetSnapshot(&m,0).state==S2_FRBC_INVALID_CONFIG);
 c.volumeLitres=100000;S2_FRBC_Initialize(&m,&c);S2_FRBC_Observe(&m,950,true,0);
 s=S2_FRBC_GetSnapshot(&m,0);assert(s.capacityWh==11046389u&&s.storedWh==s.capacityWh);
 /* Live control-band updates preserve the sensor sample and its timestamp. */
 c.volumeLitres=200;S2_FRBC_Initialize(&m,&c);S2_FRBC_Observe(&m,480,true,100);
 S2_FRBC_SetHeatingBand(&m,450,510,true);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.bandAvailable&&s.minimumDeciC==450&&s.maximumDeciC==510);
 assert(s.state==S2_FRBC_READY&&s.fillPermille==500&&s.capacityWh==1395);
 S2_FRBC_SetHeatingBand(&m,400,460,true);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.fillPermille==1000&&s.aboveMaximum&&m.observedMs==100);
 assert(S2_FRBC_GetSnapshot(&m,30100).state==S2_FRBC_STALE);
 S2_FRBC_SetHeatingBand(&m,0,0,false);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.state==S2_FRBC_BAND_UNAVAILABLE&&!s.storageAvailable&&!s.bandAvailable&&s.temperatureAvailable);
 S2_FRBC_SetHeatingBand(&m,450,510,true);assert(S2_FRBC_GetSnapshot(&m,100).state==S2_FRBC_READY);
 S2_FRBC_SetInstallation(&m,200,8000);s=S2_FRBC_GetSnapshot(&m,100);
 assert(s.thermalOutputW==8000&&s.fillTimeAvailable&&s.estimatedFillSeconds==314);
 assert(m.observedMs==100);
 S2_FRBC_SetInstallation(&m,200,0);s=S2_FRBC_GetSnapshot(&m,100);
 assert(!s.fillTimeAvailable&&s.storageAvailable);
 S2_FRBC_SetInstallation(&m,0,8000);s=S2_FRBC_GetSnapshot(&m,100);
 assert(!s.fillTimeAvailable&&!s.storageAvailable&&s.state==S2_FRBC_UNCONFIGURED);
 puts("FRBC thermal shadow: energy units, bounds, missing configuration, fresh/invalid/stale sensors, timer wrap and read-only snapshots passed.");
 return 0;
}
