#include "hybrid_heating.h"
#include <assert.h>
#include <stdio.h>

static HYBRID_HEATING_DATA data;
static HYBRID_HEATING_INPUT in;
static void fresh(void)
{
    HYBRID_HEATING_Initialize(&data);
    in=(HYBRID_HEATING_INPUT){0};
    in.enabled=in.allowed=in.heatingSelected=in.heatingSide=in.valid=true;
    in.temperatureDeciC=350;in.targetDeciC=400;in.restartDeciC=350;in.delaySeconds=1800;
    HYBRID_HEATING_Update(&data,&in);
}
static void at(uint32_t seconds,int16_t temperature)
{
    in.nowSeconds=seconds;in.temperatureDeciC=temperature;
    HYBRID_HEATING_Update(&data,&in);
}
int main(void)
{
    assert(HYBRID_HEATING_DecodeDelay(0)==60);
    assert(HYBRID_HEATING_DecodeDelay(65535)==60);
    assert(HYBRID_HEATING_DecodeDelay(122)==60);
    assert(HYBRID_HEATING_DecodeDelay(1)==0);
    assert(HYBRID_HEATING_DecodeDelay(61)==60);
    assert(HYBRID_HEATING_DecodeDelay(31)==30); // preserve an existing configured delay
    assert(HYBRID_HEATING_DecodeDelay(121)==120);
    fresh();in.delaySeconds=0;at(0,350);assert(data.request); // zero = immediate
    at(1,400);assert(!data.request);
    fresh();in.delaySeconds=7201;at(0,350);assert(data.state==HYBRID_INVALID);
    fresh();in.delaySeconds=7200;at(7199,330);assert(!data.request);
    at(7200,330);assert(data.request);
    fresh();assert(data.state==HYBRID_TIMING&&!data.request);
    for(unsigned t=1;t<1800;t++)at(t,(int16_t)(300+t%51));
    assert(data.elapsedSeconds==1799&&!data.request);
    at(1800,350);assert(data.request&&data.state==HYBRID_ASSISTING);
    at(2000,399);assert(data.request); // partial rise does not release
    at(2010,400);assert(!data.request&&!data.cycle&&data.elapsedSeconds==0);
    at(2020,390);assert(!data.cycle); // no chatter inside restart band
    at(2030,350);assert(data.cycle&&data.elapsedSeconds==0);

    fresh();at(600,330);in.heatingSide=false;at(601,330);
    assert(data.state==HYBRID_PAUSED&&data.elapsedSeconds==600&&!data.request);
    at(7200,330);in.heatingSide=true;at(7201,330);
    assert(data.elapsedSeconds==600);at(8401,330);assert(data.request);
    in.heatingSide=false;at(8402,330);assert(!data.request);
    in.heatingSide=true;at(9500,330);assert(data.request); // latched assistance resumes

    fresh();at(1800,330);assert(data.request);
    in.valid=false;at(1801,330);assert(!data.request&&data.state==HYBRID_INVALID);
    at(9000,330);in.valid=true;at(9001,330);assert(data.request&&data.elapsedSeconds==1800);
    in.allowed=false;at(9002,330);assert(!data.request&&!data.cycle&&data.elapsedSeconds==0);
    in.allowed=true;at(10000,330);assert(!data.request&&data.elapsedSeconds==0);
    in.enabled=false;at(10001,330);assert(data.state==HYBRID_DISABLED&&!data.cycle);
    fresh();in.heatingSelected=false;at(3000,330);assert(!data.cycle&&data.reason==HYBRID_REASON_MODE);

    fresh();at(1000,330);in.delaySeconds=600;at(1001,330);assert(data.request);
    in.delaySeconds=3600;at(1002,330);assert(data.request); // don't drop a latched request
    in.targetDeciC=320;at(1003,330);assert(!data.request);
    fresh();in.valid=false;at(10,-9999);assert(data.state==HYBRID_INVALID&&!data.request);
    in.valid=true;in.targetDeciC=0;at(20,300);assert(data.state==HYBRID_INVALID);
    fresh();data.lastSeconds=UINT32_MAX-10;in.nowSeconds=9;
    HYBRID_HEATING_Update(&data,&in);assert(data.elapsedSeconds==20);
    HYBRID_HEATING_Initialize(&data);at(10,350);assert(data.elapsedSeconds==0&&!data.request);
    puts("Hybrid cycle, bouncing temperature, latching, DHW pause, invalid input, OFF, disable, target/delay edits and timer wrap: PASS");
}
