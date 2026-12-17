import argparse,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args();r=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
s=(r/'src/app_s2_comm_test.c').read_text();start=s.index('void APP_S2_COMM_TEST_ApplyEnablePolicy(');brace=s.index('{',start);i=brace+1;depth=1
while depth:
 depth+=(s[i]=='{')-(s[i]=='}');i+=1
policy=s[start:i]
stubs=r"""
#include "s2_connection_same54.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool armed,running,passed,observerReady=true,wasEnabled,ownerRetry;
static uint32_t ownerRetryAt,timeMs;
static uint32_t milliseconds(void){return timeMs;}
static bool APP_S2_PAIRING_BlocksSession(void){return false;}
static struct {bool active;} messages;
static int power;
static uint8_t ownerRequest[16];
static S2_CONNECTION_VALUES endpoint;
static bool endpointReady=true,hasEndpoint=true;
static uint32_t observedPings,observedPongs,publishedRevision,publishedMs;
static int reportedPowerState;
static bool readable=true,present;
static S2_INSTALLATION_VALUES saved={200,80,1,3,0};
static S2_INSTALLATION_RUNTIME runtime;
static unsigned stops;
#define SYS_CONSOLE_PRINT(...) ((void)0)
bool S2_INSTALLATION_EnsureLoaded(void) {return readable;}
bool S2_INSTALLATION_Current(S2_INSTALLATION_VALUES *v) {if(!present)return false;*v=saved;return true;}
void S2_INSTALLATION_SetRuntime(S2_INSTALLATION_RUNTIME s) {runtime=s;}
static void APP_S2_SESSION_Stop(void) {if(running||messages.active)stops++;}
static void S2_TEST_Reset(void *p) {(void)p;messages.active=false;}
bool S2_CONNECTION_EnsureLoaded(void) {return true;}
const S2_CONNECTION_VALUES *S2_CONNECTION_Current(void) {return hasEndpoint?&endpoint:NULL;}
bool S2_CONNECTION_PrepareTokens(void) {return endpointReady;}
static void S2_POWER_Initialize(int *p) {*p=0;}
"""
main=r"""
int main(void) {
 APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!armed&&!running&&!stops&&runtime==S2_RUNTIME_DISABLED);
 present=true;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!armed&&!stops);
 saved.enabled=1;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed&&wasEnabled&&runtime==S2_RUNTIME_WAITING);
 running=messages.active=passed=true;publishedRevision=99;observedPings=2;
 saved.enabled=0;APP_S2_COMM_TEST_ApplyEnablePolicy();
 assert(stops==1&&!armed&&!running&&!messages.active&&!passed&&!wasEnabled);
 assert(!publishedRevision&&!observedPings&&runtime==S2_RUNTIME_DISABLED&&saved.litres==200&&saved.thermal100W==80);

 APP_S2_COMM_TEST_ApplyEnablePolicy();assert(stops==1);
 saved.enabled=1;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed&&wasEnabled);
 /* A blocked attempt is not retried continuously without an off/on transition. */
 armed=false;runtime=S2_RUNTIME_BLOCKED;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!armed&&runtime==S2_RUNTIME_BLOCKED);
 ownerRetry=true;ownerRetryAt=timeMs;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!armed);timeMs+=60000;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed&&!ownerRetry);
 ownerRetry=true;saved.enabled=0;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!ownerRetry&&!armed);saved.enabled=1;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed);
 running=true;readable=false;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!running&&!armed&&runtime==S2_RUNTIME_DISABLED);
 readable=true;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed);
 running=true;messages.active=true;endpoint.request[0]=1;
 APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!running&&!messages.active&&armed);
 running=true;endpoint.request[0]=2;endpointReady=false;
 APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!running&&!armed&&runtime==S2_RUNTIME_BLOCKED);
 endpointReady=true;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(armed);
 hasEndpoint=false;APP_S2_COMM_TEST_ApplyEnablePolicy();assert(!armed&&runtime==S2_RUNTIME_BLOCKED);
 puts("Actual S2 owner policy: default off, start/stop, idempotence, retained commissioning, blocked retry and unreadable configuration passed.");return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 src=Path(d)/'enable.c';src.write_text(stubs+policy+main);exe=Path(d)/('enable.exe' if os.name=='nt' else 'enable')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'src/files/s2'),str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
main=(r/'src/main.c').read_text();assert main.index('APP_S2_COMM_TEST_ApplyEnablePolicy();')<main.index('APP_S2_SESSION_Tasks();')
print('Main-loop policy runs before S2 session progression.')
