#include "s2_installation_same54.h"
#include "s2_comm_test_config.h"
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
    assert(at>=256&&at<304); writes++;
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
int main(void) {
 S2_INSTALLATION_SAME54 adapter;S2_INSTALLATION_IO io;S2_INSTALLATION_STORE store,reboot;
 S2_INSTALLATION_VALUES a={200,80,1,3,0},b={300,120,3,3,0};uint8_t baseline[4096],byte=7;int n;unsigned mode;
 reset();hw.configured=false;assert(!S2_INSTALLATION_SAME54_Init(&adapter,&io)&&writes==0);
 reset();hw.locked=true;assert(!S2_INSTALLATION_SAME54_Init(&adapter,&io));
 reset();hw.busy=true;hw.ready=false;freezeClock=true;
 assert(!S2_INSTALLATION_SAME54_Init(&adapter,&io)&&adapter.error==S2_SEE_TIMEOUT);
 reset();assert(S2_INSTALLATION_SAME54_Init(&adapter,&io)&&writes==0);
 assert(!io.write(io.user,2,0,&byte,1));assert(!io.write(io.user,0,24,&byte,1));
 ignoreWrite=true;assert(!io.write(io.user,0,0,&byte,1)&&adapter.error==S2_SEE_VERIFY_ERROR);
 for(mode=0;mode<2;mode++) {
  reset();buffered=mode!=0;assert(S2_INSTALLATION_SAME54_Init(&adapter,&io));
  assert(S2_INSTALLATION_Load(&store,&io)&&S2_INSTALLATION_Save(&store,&a));memcpy(baseline,disk,sizeof(disk));
  for(n=0;n<=28;n++) {
   reset();buffered=mode!=0;memcpy(disk,baseline,sizeof(disk));powerCycle();
   assert(S2_INSTALLATION_SAME54_Init(&adapter,&io));assert(S2_INSTALLATION_Load(&store,&io));cut=n;
   (void)S2_INSTALLATION_Save(&store,&b);powerCycle();assert(S2_INSTALLATION_SAME54_Init(&adapter,&io));
   assert(S2_INSTALLATION_Load(&reboot,&io)&&reboot.active>=0);
   assert(reboot.values.litres==200||reboot.values.litres==300);
   assert(cache[255]==255&&cache[304]==255&&cache[1024]==255&&cache[2048]==255);
  }
 }
 reset();assert(S2_INSTALLATION_EnsureLoaded());assert(!S2_INSTALLATION_Current(&a));
 {uint16_t report[S2_INSTALLATION_REPORT_WORDS];assert(S2_INSTALLATION_Report(report)&&report[0]==3&&report[7]==S2_INSTALLATION_EMPTY&&report[8]==0&&report[10]==(TULIP_S2_COMM_TEST_ENABLE?S2_RUNTIME_DISABLED:S2_RUNTIME_UNAVAILABLE));}
 a.litres=200;a.thermal100W=80;a.phases=1;a.flags=3;
 assert(S2_INSTALLATION_Apply(&a));assert(S2_INSTALLATION_Current(&b)&&b.litres==200);
 {uint16_t report[S2_INSTALLATION_REPORT_WORDS];assert(S2_INSTALLATION_Report(report)&&report[0]==3&&report[1]==200&&report[2]==80&&report[7]==S2_INSTALLATION_OK);}
 {uint16_t report[S2_INSTALLATION_REPORT_WORDS];
  const uint16_t expected[S2_INSTALLATION_REPORT_WORDS]={3,200,80,1,3,1,0,1,0,TULIP_S2_COMM_TEST_ENABLE?1:0,TULIP_S2_COMM_TEST_ENABLE?S2_RUNTIME_DISABLED:S2_RUNTIME_UNAVAILABLE};
  assert(S2_INSTALLATION_Report(report)&&!memcmp(report,expected,sizeof(expected)));}
 {S2_INSTALLATION_BATCH batch={0};uint16_t report[S2_INSTALLATION_REPORT_WORDS];
  assert(S2_INSTALLATION_Stage(&batch,0xc035,1));assert(S2_INSTALLATION_ApplyBatch(&batch,&b));
  assert(b.enabled==1&&b.litres==200);assert(S2_INSTALLATION_Report(report)&&report[8]==1&&report[10]==(TULIP_S2_COMM_TEST_ENABLE?S2_RUNTIME_WAITING:S2_RUNTIME_UNAVAILABLE));
  S2_INSTALLATION_SetRuntime(S2_RUNTIME_CONNECTED);assert(S2_INSTALLATION_Report(report)&&report[10]==(TULIP_S2_COMM_TEST_ENABLE?S2_RUNTIME_CONNECTED:S2_RUNTIME_UNAVAILABLE));
  memset(&batch,0,sizeof(batch));assert(S2_INSTALLATION_Stage(&batch,0xc035,0));assert(S2_INSTALLATION_ApplyBatch(&batch,&b));
  assert(!b.enabled&&b.thermal100W==80);assert(S2_INSTALLATION_Report(report)&&report[8]==0&&report[10]==(TULIP_S2_COMM_TEST_ENABLE?S2_RUNTIME_DISABLED:S2_RUNTIME_UNAVAILABLE));
 }
 puts("SAME54 installation backend: bounded faults, profile checks, buffered durability, interruption recovery and EEPROM/token isolation passed.");return 0;
}

void S2_CONNECTION_Report(uint16_t *words) {memset(words,0,26*sizeof(uint16_t));}
