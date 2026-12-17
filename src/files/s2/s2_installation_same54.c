#include "s2_installation_same54.h"
#include <files/s2/s2_token_store_same54_hw.h>
#include <string.h>
#include "s2_comm_test_config.h"
#include "s2_connection_same54.h"
typedef char layout_check[(SEEP_ADDR_S2_INSTALLATION_SLOT0>=148u &&
 SEEP_ADDR_S2_INSTALLATION_SLOT0+S2_INSTALLATION_RECORD_SIZE<=SEEP_ADDR_S2_INSTALLATION_SLOT1 &&
 SEEP_ADDR_S2_INSTALLATION_SLOT1+S2_INSTALLATION_RECORD_SIZE<=SEEP_ADDR_S2_TOKEN_SLOT0)?1:-1];

typedef struct { uint64_t start,limit; unsigned polls; } DEADLINE;
static bool fail(S2_INSTALLATION_SAME54 *s,S2_SEE_ERROR error) {
    s->error=error; return false;
}
static bool begin(S2_INSTALLATION_SAME54 *s,DEADLINE *d) {
    uint32_t hz;
    if(!s||!s->initialized) { if(s) s->error=S2_SEE_DISABLED; return false; }
    hz=S2_SEE_HW_Frequency();
    if(!hz) return fail(s,S2_SEE_CONFIGURATION);
    s->error=S2_SEE_OK; d->start=S2_SEE_HW_Now();
    d->limit=((uint64_t)hz*S2_SEE_TIMEOUT_MS+999u)/1000u; d->polls=0;
    return true;
}
static bool waitReady(S2_INSTALLATION_SAME54 *s,DEADLINE *d,bool complete,bool durable) {
    for(;;) {
        S2_SEE_HW_STATE st=S2_SEE_HW_State();
        if(!st.configured) return fail(s,S2_SEE_CONFIGURATION);
        if(st.locked) return fail(s,S2_SEE_LOCKED);
        if(st.controllerError) return fail(s,S2_SEE_CONTROLLER_ERROR);
        if(++d->polls>S2_SEE_POLL_LIMIT||S2_SEE_HW_Now()-d->start>=d->limit)
            return fail(s,S2_SEE_TIMEOUT);
        if(!st.busy&&st.ready&&(!complete||st.complete)&&(!durable||!st.loaded)) return true;
    }
}
static bool range(S2_INSTALLATION_SAME54 *s,unsigned slot,size_t offset,size_t length) {
    if(slot>1||offset>S2_INSTALLATION_RECORD_SIZE||length>S2_INSTALLATION_RECORD_SIZE-offset)
        return fail(s,S2_SEE_ARGUMENT);
    return true;
}
static size_t address(unsigned slot,size_t offset) { return (slot?SEEP_ADDR_S2_INSTALLATION_SLOT1:SEEP_ADDR_S2_INSTALLATION_SLOT0)+offset; }
static bool readBytes(void *user,unsigned slot,size_t offset,void *data,size_t length) {
    S2_INSTALLATION_SAME54 *s=user; DEADLINE d; size_t i;
    if(!begin(s,&d)) return false;
    if((!data&&length)||!range(s,slot,offset,length)) return fail(s,S2_SEE_ARGUMENT);
    for(i=0;i<length;i++) {
        if(!waitReady(s,&d,false,false)) return false;
        ((uint8_t *)data)[i]=S2_SEE_HW_Read(address(slot,offset+i));
    }
    return true;
}
static bool writeBytes(void *user,unsigned slot,size_t offset,const void *data,size_t length) {
    S2_INSTALLATION_SAME54 *s=user; DEADLINE d; size_t i;
    if(!begin(s,&d)) return false;
    if((!data&&length)||!range(s,slot,offset,length)) return fail(s,S2_SEE_ARGUMENT);
    for(i=0;i<length;i++) {
        size_t at=address(slot,offset+i); uint8_t value=((const uint8_t *)data)[i];
        if(!waitReady(s,&d,false,false)) return false;
        if(S2_SEE_HW_Read(at)==value) continue; /* Avoid unnecessary wear. */
        S2_SEE_HW_ClearComplete(); S2_SEE_HW_Write(at,value);
        if(!waitReady(s,&d,true,false)) return false;
        if(S2_SEE_HW_Read(at)!=value) return fail(s,S2_SEE_VERIFY_ERROR);
    }
    return true;
}
static bool syncBytes(void *user) {
    S2_INSTALLATION_SAME54 *s=user; DEADLINE d; S2_SEE_HW_STATE st;
    if(!begin(s,&d)||!waitReady(s,&d,false,false)) return false;
    st=S2_SEE_HW_State();
    if(st.loaded) {
        /* SEEWRC acknowledges AHB writes, not a new completion requirement
         * for SEEFLUSH. Require drained LOAD, no BUSY and command-ready. */
        S2_SEE_HW_Flush();
        return waitReady(s,&d,false,true);
    }
    return waitReady(s,&d,false,true);
}
bool S2_INSTALLATION_SAME54_Init(S2_INSTALLATION_SAME54 *s,S2_INSTALLATION_IO *io) {
    DEADLINE d;
    if(io) memset(io,0,sizeof(*io));
    if(!s) return false;
    memset(s,0,sizeof(*s));
    if(!io) return fail(s,S2_SEE_ARGUMENT);
    s->initialized=true;
    if(!begin(s,&d)||!waitReady(s,&d,false,false)) { s->initialized=false; return false; }
    io->user=s; io->read=readBytes; io->write=writeBytes; io->sync=syncBytes;
    return true;
}
void S2_INSTALLATION_SAME54_Disable(S2_INSTALLATION_SAME54 *s) {
    if(s) { s->initialized=false; s->error=S2_SEE_DISABLED; }
}

static S2_INSTALLATION_SAME54 installationBackend;
static S2_INSTALLATION_STORE installation;
static bool loaded,attempted;
static uint64_t lastAttempt;
bool S2_INSTALLATION_EnsureLoaded(void) {
 S2_INSTALLATION_IO io;uint32_t hz;uint64_t now;
 if(loaded)return true;
 hz=S2_SEE_HW_Frequency();now=S2_SEE_HW_Now();
 if(attempted&&hz&&now-lastAttempt<(uint64_t)hz*60u)return false;
 attempted=true;lastAttempt=now;
 if(!S2_INSTALLATION_SAME54_Init(&installationBackend,&io))return false;
 loaded=S2_INSTALLATION_Load(&installation,&io);return loaded;
}
bool S2_INSTALLATION_Apply(const S2_INSTALLATION_VALUES *v) {
 if(!S2_INSTALLATION_EnsureLoaded())return false;
 if(!S2_INSTALLATION_Save(&installation,v)) {loaded=false;return false;}
 return true;
}
bool S2_INSTALLATION_Current(S2_INSTALLATION_VALUES *v) {
 if(!loaded||installation.active<0||!v)return false;
 *v=installation.values;return true;
}
bool S2_INSTALLATION_ApplyBatch(const S2_INSTALLATION_BATCH *batch,S2_INSTALLATION_VALUES *applied) {
 S2_INSTALLATION_VALUES values;
 if(!applied||!S2_INSTALLATION_EnsureLoaded()||
    !S2_INSTALLATION_ResolveBatch(batch,installation.active>=0?&installation.values:NULL,&values)||
    !S2_INSTALLATION_Apply(&values))return false;
 *applied=values;return true;
}
static S2_INSTALLATION_RUNTIME runtimeState=S2_RUNTIME_DISABLED;
void S2_INSTALLATION_SetRuntime(S2_INSTALLATION_RUNTIME state) {
 if(state<=S2_RUNTIME_UNAVAILABLE)runtimeState=state;
}
bool S2_INSTALLATION_Report(uint16_t words[S2_INSTALLATION_REPORT_WORDS]) {
 bool ready;
 if(!words)return false;
 memset(words,0,sizeof(uint16_t)*S2_INSTALLATION_REPORT_WORDS);
 ready=S2_INSTALLATION_EnsureLoaded();
 words[0]=S2_INSTALLATION_REPORT_SCHEMA;
 if(ready&&installation.active>=0) {
  words[1]=installation.values.litres;words[2]=installation.values.thermal100W;
  words[3]=installation.values.phases;words[4]=installation.values.flags;
  words[5]=(uint16_t)installation.generation;words[6]=(uint16_t)(installation.generation>>16);
  words[8]=installation.values.enabled;
 }
 words[7]=(uint16_t)(ready?installation.result:S2_INSTALLATION_IO_ERROR);
 words[9]=TULIP_S2_COMM_TEST_ENABLE?1:0;
 words[10]=!words[9]?S2_RUNTIME_UNAVAILABLE:!words[8]?S2_RUNTIME_DISABLED:
     runtimeState==S2_RUNTIME_DISABLED?S2_RUNTIME_WAITING:runtimeState;
 S2_CONNECTION_Report(words+11);
 return true; /* Versioned default-off report, even on a blank device. */
}
