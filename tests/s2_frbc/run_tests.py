import argparse,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args()
r=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory() as directory:
 exe=Path(directory)/('frbc.exe' if os.name=='nt' else 'frbc')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'src/files/s2'),str(r/'src/files/s2/s2_frbc.c'),str(r/'tests/s2_frbc/test_frbc.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
# No ADC algorithm or plant-control call is added to the model; the new adapter
# notification must follow the existing real conversion, never a cache timer.
s=(r/'src/app_in_outputs.c').read_text()
assert s.index('AdcVerwerk();')<s.index('APP_S2_COMM_TEST_ObserveHeatingTemperature(')<s.index('DMAC_ChannelTransfer(',s.index('AdcVerwerk();'))
print('ADC integration ordering verified: notification after conversion, before next DMA request.')

# Exercise the actual read-only heating-band adapter with plant/cache stubs.
source=(r/'src/files/heating_mode.c').read_text()
start=source.index('bool HEATING_MODE_GetBufferBand(');brace=source.index('{',start);end=brace+1;depth=1
while depth:
 depth+=(source[end]=='{')-(source[end]=='}');end+=1
adapter=source[start:end]
stubs=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define HEATING 1
#define MASTER_HEATPUMP_IN_CASCADE 0
#define ADDRESS_AIR_CONDITIONER_RETURN_DIFFERENCE 0x11a
static struct {bool heatingCurveSet;} heating_mode_data;
static bool regulateOnTempSensorInBufferHeating=true;
static int mode=HEATING;
static int16_t fixed=500;
static uint16_t curve=50,diff=5;
static int getActiveStateValue(void) {return mode;}
static int16_t getHeatingSetpoint(void) {return fixed;}
static uint16_t getHeatpumpHeatingSetpoint(void) {return curve;}
static uint16_t getDataFromMemoryCallable(uint16_t address,uint16_t unit) {
 assert(address==0x11a&&unit==0);return diff;
}
"""
main=r"""
int main(void) {
 int16_t low,high;
 assert(HEATING_MODE_GetBufferBand(&low,&high)&&low==450&&high==510);
 fixed=450;diff=3;assert(HEATING_MODE_GetBufferBand(&low,&high)&&low==420&&high==460);
 heating_mode_data.heatingCurveSet=true;curve=40;
 assert(HEATING_MODE_GetBufferBand(&low,&high)&&low==370&&high==410);
 diff=0;assert(!HEATING_MODE_GetBufferBand(&low,&high)&&low==0&&high==0);
 diff=65535;assert(!HEATING_MODE_GetBufferBand(&low,&high));
 diff=5;mode=2;assert(!HEATING_MODE_GetBufferBand(&low,&high));
 mode=HEATING;regulateOnTempSensorInBufferHeating=false;
 assert(!HEATING_MODE_GetBufferBand(&low,&high));
 regulateOnTempSensorInBufferHeating=true;heating_mode_data.heatingCurveSet=false;
 fixed=-9999;assert(!HEATING_MODE_GetBufferBand(&low,&high));
 fixed=30;assert(!HEATING_MODE_GetBufferBand(&low,&high));
 assert(!HEATING_MODE_GetBufferBand(0,&high));
 puts("Actual heating-band adapter: fixed/curve targets, configured differential, existing +1 C stop margin and unavailable modes passed.");return 0;
}
"""
with tempfile.TemporaryDirectory() as directory:
 src=Path(directory)/'band.c';src.write_text(stubs+adapter+main)
 exe=Path(directory)/('band.exe' if os.name=='nt' else 'band')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
