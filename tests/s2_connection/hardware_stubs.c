#include "s2_token_store_same54.h"
#include <files/s2/s2_token_store_same54_hw.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static S2_SEE_HW_STATE hw;
static uint8_t cache[4096],disk[4096];
static uint64_t ticks;
static uint32_t hz;
static unsigned writes,flushes,delay;
static bool buffered,stuck,freezeClock,ignoreWrite,flushError;
static int cut;
S2_SEE_HW_STATE S2_SEE_HW_State(void) {
    if(delay&&!stuck&&!--delay) {
        hw.busy=false; hw.ready=true; hw.complete=true;
    }
    return hw;
}
uint64_t S2_SEE_HW_Now(void) { if(!freezeClock) ticks++; return ticks; }
uint32_t S2_SEE_HW_Frequency(void) { return hz; }
uint8_t S2_SEE_HW_Read(size_t at) { assert(at<sizeof(cache)); return cache[at]; }
void S2_SEE_HW_ClearComplete(void) { hw.complete=false; }
void S2_SEE_HW_Write(size_t at,uint8_t value) {
    assert((at>=304&&at<1020)||(at>=3072&&at<3788)||(at>=1024&&at<1592)||(at>=2048&&at<2616)); writes++;
    if(cut==0) { hw.controllerError=true; return; }
    if(cut>0) cut--;
    if(!ignoreWrite) { cache[at]=value; if(!buffered) disk[at]=value; }
    hw.loaded=buffered; hw.busy=true; hw.ready=false; delay=2;
}
void S2_SEE_HW_Flush(void) {
    flushes++;
    if(flushError) { hw.controllerError=true; return; }
    if(!stuck) { memcpy(disk,cache,sizeof(disk)); hw.loaded=false; }
    hw.busy=true; hw.ready=false; delay=2;
    /* Deliberately don't rely on SEEWRC as flush completion. */
}
static void reset(void) {
    memset(&hw,0,sizeof(hw)); hw.configured=true; hw.ready=true;
    memset(cache,255,sizeof(cache)); memcpy(disk,cache,sizeof(disk));
    hz=1000000; ticks=0; writes=flushes=delay=0;
    buffered=stuck=freezeClock=ignoreWrite=flushError=false; cut=-1;
}
static void powerCycle(void) {
    memcpy(cache,disk,sizeof(cache)); hw.controllerError=false; hw.busy=false;
    hw.loaded=false; hw.complete=false; hw.ready=true; delay=0; cut=-1;
}
