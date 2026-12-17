#include "s2_power.h"
#include <string.h>
void S2_POWER_Initialize(S2_POWER *p) {if(p)memset(p,0,sizeof(*p));}
void S2_POWER_Observe(S2_POWER *p,unsigned phases,uint16_t a,uint16_t b,uint16_t c,
    uint16_t high,uint16_t low,uint32_t now,uint32_t utc) {
    if(!p)return;
    p->revision++;p->observedMs=now;p->observedUtc=utc;p->deciwatts=0;
    if(a==UINT16_MAX||b==UINT16_MAX||c==UINT16_MAX||high==UINT16_MAX) {
        p->state=S2_POWER_INVALID;return;
    }
    if(a==0&&b==0&&c==0) {p->state=S2_POWER_UNAVAILABLE;return;}
    /* No assumption of balanced active power and no V*I substitute. The block
     * supplies total active power, not individual three-phase active powers. */
    if(phases!=1||b!=0||c!=0) {p->state=S2_POWER_PHASE_UNSUPPORTED;return;}
    if(a==0) {p->state=S2_POWER_INVALID;return;}
    p->deciwatts=((uint32_t)high<<16)|low;
    p->state=utc?S2_POWER_VALID:S2_POWER_TIME_UNAVAILABLE;
}
S2_POWER_STATE S2_POWER_GetState(const S2_POWER *p,uint32_t now) {
    if(!p)return S2_POWER_UNAVAILABLE;
    if(p->state==S2_POWER_VALID && (uint32_t)(now-p->observedMs)>=S2_POWER_MAX_AGE_MS)
        return S2_POWER_STALE;
    return p->state;
}
