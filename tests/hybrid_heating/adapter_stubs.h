#include "hybrid_heating.h"
#include "eeprom.h"
#include "modbus/heatpump_parameters.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define HEATING 1
#define HOT_WATER_HEATING 5
#define HOT_WATER_HEATING_INITIALIZE_HOT_WATER 6
#define ACTIVE 2
#define VALVE_IS_ON_HEATING_CIRCUIT 0
#define ALARM_HEATPUMP_COMMUNICATION 0
#define NTC_HEATING_BUFFER 0
#define SYS_CONSOLE_PRINT(...) ((void)0)
HYBRID_HEATING_DATA hybridHeatingData;
static bool heatingOutputsPermitted,previousHybridEnabled;
static uint16_t storage[4096];
uint16_t UserParameters[REGISTERS_AMOUNT_USER_PARAMETERS][PARAMETERS_ARRAY_LENGTH];
static struct {bool heatpumpForcedOff;} app_active_mode_controllerData;
static struct {int state; bool heatingCurveSet;} combined;
static struct {bool heatingCurveSet,coolingCurveSet;} heatingMode,coolingMode,hotWaterCoolingMode;
static bool thermostat=true,evu,valve,commAlarm,freshSample=true;
static bool normalElement,combinedElement,emergency,testMode,hybridRelay,elementRelay;
static uint32_t seconds=30,writes;
static int mode=HEATING,sterilisation;
static int16_t temperature=330;
static uint32_t lastTemperatureUpdateSeconds;
static bool temperatureSampleReceived;
uint16_t ReadSmartEeprom16(uint32_t a){return storage[a];}
uint8_t ReadSmartEeprom8(uint32_t a){return (uint8_t)storage[a];}
void WriteSmartEeprom16(uint32_t a,uint16_t v){storage[a]=v;writes++;}
static bool GetEvuContact(void){return evu;}
static bool GetThermostatContact(void){return thermostat;}
static uint32_t getsystemOnCounter(void){return seconds;}
static int16_t getHeatingSetpoint(void){return (int16_t)(storage[SEEP_ADDR_HEATING_SETPOINT]*10);}
static int getActiveStateValue(void){return mode;}
#define getHotWaterHeatingModeData() combined
static int getSterilisationMode(void){return sterilisation;}
static bool getStatus3WayValve(void){return valve;}
static int16_t GetNtcTemperature(int n){(void)n;return temperature;}
static bool GetAlarmStatus(int n){(void)n;return commAlarm;}
static bool getHeatingElementBoolFromHotwaterHeatingMode(void){return combinedElement;}
static bool getHeatingElementBoolFromHeatingMode(void){return normalElement;}
static bool getHeatingElementBoolFromEmergencyMode(void){return emergency;}
static bool getHeatingElementOnTestMode(void){return testMode;}
static void HybridActiveRelaySet(void){hybridRelay=true;}
static void HybridActiveRelayClear(void){hybridRelay=false;}
static void TurnOnHeatingElementHeatingBuffer(void){elementRelay=true;}
static void TurnOffHeatingElementHeatingBuffer(void){elementRelay=false;}
enum {CIRCULATION_PUMP_INITIALIZE,CIRCULATION_PUMP_OFF,CIRCULATION_PUMP_ON,
    CIRCULATION_PUMP_LAG_TIME,CIRCULATION_PUMP_TOO_LONG_OFF};
static struct {int state; bool temperatureTooLowForPumpToBeOn;} circulation_pump_data;
static bool circulationRelay;
static uint32_t circulationSeconds;
#define getHeatingModeData() heatingMode
#define getCoolingModeData() coolingMode
#define getHotWaterCoolingModeData() hotWaterCoolingMode
static int16_t getHeatpumpHeatingSetpoint(void){return 40;}
static int16_t getHeatpumpCoolingSetpoint(void){return 20;}
static int16_t getCoolingSetpoint(void){return 200;}
static void checkLowBufferTemperature(int16_t a,int16_t b,int16_t c,int16_t d){(void)a;(void)b;(void)c;(void)d;}
static int16_t getExternalAmbientTemperature(int a){(void)a;return 4;}
static bool HybridActiveRelayGet(void){return hybridRelay;}
static bool getStatusHeatingElementHeatingBuffer(void){return elementRelay;}
static void TurnOffCirculationPump(void){circulationRelay=false;}
static void TurnOnCirculationPump(void){circulationRelay=true;}
static void setSecondCounterCirculationPumpTask(uint32_t n){circulationSeconds=n;}
static uint32_t getSecondCounterCirculationPumpTask(void){return circulationSeconds;}
uint32_t ReadSmartEeprom32(uint32_t a){return storage[a];}
static bool circulationPumpConditions(void){return !hybridRelay&&!elementRelay;}
static void CIRCULATION_PUMP_Initialize(void){circulation_pump_data.state=CIRCULATION_PUMP_INITIALIZE;}
bool NTC_HeatingTemperatureFresh(uint32_t,uint32_t);
static void applyHeatingAuxiliaryOutputs(void);
