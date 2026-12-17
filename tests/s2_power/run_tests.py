import argparse,subprocess,tempfile,os
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args()
r=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/('test.exe' if os.name=='nt' else 'test')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'src/files/s2'),str(r/'src/files/s2/s2_power.c'),str(r/'tests/s2_power/test_power.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

# Compile the actual existing parser and new observer registration with cache stubs.
source=(r/'src/files/modbus/heatpump.c').read_text()
def function(start):
 begin=source.index(start);brace=source.index('{',begin);depth=1;end=brace+1
 while depth:
  depth+=(source[end]=='{')-(source[end]=='}');end+=1
 return source[begin:end]
registration=function('bool Heatpump_RegisterReadObserver(')
parser=function('static void parseReadRegs(')
stubs=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef void (*HEATPUMP_READ_OBSERVER)(void*,uint8_t,uint16_t,uint16_t);
static HEATPUMP_READ_OBSERVER readObserver;
static void *readObserverUser;
#define MODBUS_ADDRESS_INDEX 0
#define MODBUS_REG_ADDRESS_MSB_INDEX 2
#define MODBUS_REG_ADDRESS_LSB_INDEX 3
#define MODBUS_REG_AMOUNT_MSB_INDEX 4
#define MODBUS_REG_AMOUNT_LSB_INDEX 5
#define MODBUS_BYTES_RETURNED_INDEX 2
#define MAX_AMOUNT_HEATPUMPS_IN_CASCADE 16
#define RX_BUFFER_HEATPUMP_SIZE 256
static unsigned writes,calls;
static void saveDataToMemory(uint16_t a,uint16_t v,uint8_t device) {
 assert(a==0x3be + writes%2);assert(v==11+writes%2);assert(device==1);writes++;
}
static void observed(void *u,uint8_t device,uint16_t first,uint16_t count) {
 assert(u==&writes&&device==1&&first==0x3be&&count==2&&writes==2);calls++;
}
"""
main=r"""
int main(void) {
 uint8_t tx[]={1,3,3,0xbe,0,2},rx[]={1,3,4,0,11,0,12,0,0};
 assert(!Heatpump_RegisterReadObserver(0,0));
 assert(Heatpump_RegisterReadObserver(observed,&writes));
 assert(Heatpump_RegisterReadObserver(observed,&writes));
 assert(!Heatpump_RegisterReadObserver(observed,0));
 parseReadRegs(tx,rx);assert(writes==2&&calls==1);
 rx[2]=2;parseReadRegs(tx,rx);assert(writes==2&&calls==1);
 rx[2]=4;rx[0]=0;parseReadRegs(tx,rx);assert(writes==2&&calls==1);
 rx[0]=17;parseReadRegs(tx,rx);assert(writes==2&&calls==1);
 puts("Actual Modbus parser: cache writes precede observer; invalid blocks rejected; observer ownership passed.");
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 src=Path(d)/'observer.c';src.write_text(stubs+registration+parser+main)
 exe=Path(d)/('observer.exe' if os.name=='nt' else 'observer')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
