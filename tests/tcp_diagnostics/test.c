#include "tcp_diagnostics.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint8_t *txStart,*txEnd,*txHead,*txTail,*txUnackedTail;uint16_t remoteWindow;uint8_t retryCount;struct {unsigned bTimerEnabled,bTimer2Enabled;} Flags;uint32_t eventTime,eventTime2;} TCB_STUB;
static TCB_STUB socket;static bool valid=true;static uint32_t sysTickFreq=1000;
static TCB_STUB *_TcpSocketChk(TCP_SOCKET s) {return s==1?&socket:NULL;}
static bool _TCP_TxPktValid(TCB_STUB *s) {(void)s;return valid;}
static uint32_t SYS_TMR_TickCountGet(void) {return 5000;}
/* FUNCTION */
int main(void) {
 uint8_t buffer[257];socket.txStart=buffer;socket.txEnd=buffer+257;
 socket.remoteWindow=1234;socket.retryCount=3;socket.Flags.bTimerEnabled=1;
 socket.eventTime=6000;socket.eventTime2=4000;
 TCPIP_TCP_DIAGNOSTICS info;
 for(unsigned tail=0;tail<257;tail++)for(unsigned pending=0;pending<257;pending++) {
  unsigned unacked=pending/2;socket.txTail=buffer+tail;
  socket.txUnackedTail=buffer+(tail+unacked)%257;socket.txHead=buffer+(tail+pending)%257;
  TCB_STUB saved=socket;
  assert(TCPIP_TCP_DiagnosticsGet(1,&info));
  assert(info.unsent==pending-unacked && info.unacknowledged==unacked);
  assert(info.remoteWindow==1234 && info.retries==3 && info.retryTimerEnabled);
  assert(info.nowTicks==5000 && info.retryAt==6000 && info.autoAt==4000 && info.tickFrequency==1000);
  assert(memcmp(&socket,&saved,sizeof(socket))==0);
 }
 assert(!TCPIP_TCP_DiagnosticsGet(2,&info));assert(!TCPIP_TCP_DiagnosticsGet(1,NULL));
 valid=false;assert(!TCPIP_TCP_DiagnosticsGet(1,&info));assert(info.unsent==0);
 puts("Actual TCP diagnostics: sent/unacknowledged vs unsent counts across ring wrap; invalid socket/buffer and read-only snapshot checks passed.");return 0;
}
