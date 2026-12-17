#include "s2_power.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 S2_POWER p;S2_POWER_Initialize(&p);
 assert(S2_POWER_GetState(&p,0)==S2_POWER_UNAVAILABLE);
 S2_POWER_Observe(&p,1,0,0,0,0,0,1,1);assert(p.state==S2_POWER_UNAVAILABLE);
 S2_POWER_Observe(&p,0,2300,0,0,0,12345,2,1);assert(p.state==S2_POWER_PHASE_UNSUPPORTED);
 S2_POWER_Observe(&p,3,2300,2200,2400,0,12345,3,1);assert(p.state==S2_POWER_PHASE_UNSUPPORTED);
 S2_POWER_Observe(&p,1,2300,2200,2400,0,12345,3,1);assert(p.state==S2_POWER_PHASE_UNSUPPORTED);
 S2_POWER_Observe(&p,1,2300,0,0,0,0,4,1);assert(p.state==S2_POWER_VALID&&p.deciwatts==0);
 S2_POWER_Observe(&p,1,2300,0,0,1,12345,5,1);assert(p.deciwatts==77881);
 assert(S2_POWER_GetState(&p,120004)==S2_POWER_VALID);
 assert(S2_POWER_GetState(&p,120005)==S2_POWER_STALE);
 S2_POWER_Observe(&p,1,2300,0,0,1,12345,120005,1);assert(p.revision==7&&p.state==S2_POWER_VALID);
 S2_POWER_Observe(&p,1,2300,0,0,0,1,10,0);assert(p.state==S2_POWER_TIME_UNAVAILABLE);
 S2_POWER_Observe(&p,1,65535,0,0,0,1,10,1);assert(p.state==S2_POWER_INVALID);
 S2_POWER_Observe(&p,1,2300,0,0,0,1,0xfffffff0u,1);assert(S2_POWER_GetState(&p,100)==S2_POWER_VALID);
 puts("S2 power: phase configuration, missing/zero/invalid data, word order, units, freshness and timer wrap passed.");
 return 0;
}
