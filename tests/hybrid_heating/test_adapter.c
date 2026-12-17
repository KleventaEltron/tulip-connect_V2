static void tick(uint32_t now)
{
    seconds=now;
    if(freshSample){temperatureSampleReceived=true;lastTemperatureUpdateSeconds=now;}
    updateHybridHeating();
}
static void setup(void)
{
    memset(storage,0,sizeof(storage));
    HYBRID_HEATING_Initialize(&hybridHeatingData);
    storage[SEEP_ADDR_DISPLAY_PUMP_ON]=1;
    storage[SEEP_ADDR_HYBRID_SYSTEM_ENABLED]=1;
    storage[SEEP_ADDR_HYBRID_HEATING_DELAY_MINUTES]=31; // explicitly configured 30-minute test cycle
    storage[SEEP_ADDR_HEATING_SETPOINT]=40;
    storage[SEEP_ADDR_RETURN_DIFFERENTIAL_VALUE_HEATING]=5;
    thermostat=true;evu=false;mode=HEATING;valve=false;sterilisation=0;
    freshSample=true;temperature=330;commAlarm=false;
    normalElement=combinedElement=emergency=testMode=false;
    hybridRelay=elementRelay=false;
    app_active_mode_controllerData.heatpumpForcedOff=false;
    previousHybridEnabled=false;
}
int main(void)
{
    setup();tick(30);normalElement=true;tick(40);
    assert(!hybridRelay&&!elementRelay); // legacy element state cannot start hybrid early
    tick(1830);assert(hybridRelay&&!elementRelay&&hybridHeatingData.request);
    normalElement=false;tick(1831);assert(hybridRelay); // legacy transition cannot cancel hybrid
    storage[SEEP_ADDR_HYBRID_SYSTEM_ENABLED_ON_HEATING_ELEMENT_RELAIS]=1;
    tick(1832);assert(hybridRelay&&elementRelay);
    mode=HOT_WATER_HEATING;combined.state=6;tick(1840);
    assert(!hybridRelay&&!elementRelay&&hybridHeatingData.state==HYBRID_PAUSED);
    combined.state=1;tick(9000);assert(hybridRelay&&elementRelay);
    temperature=400;tick(9001);assert(!hybridRelay&&!elementRelay);
    temperature=330;tick(9010);tick(10810);assert(hybridRelay);
    freshSample=false;tick(10816);assert(!hybridRelay&&hybridHeatingData.state==HYBRID_INVALID);
    freshSample=true;tick(10817);assert(hybridRelay);
    storage[SEEP_ADDR_EVU_CONTACT_ENABLE]=1;evu=true;tick(10818);
    assert(!hybridRelay&&!hybridHeatingData.cycle);
    evu=false;tick(11000);tick(12800);assert(hybridRelay);
    storage[SEEP_ADDR_SWITCH_HEATPUMP_ON_OFF_WITH_THERMOSTAT]=1;thermostat=false;tick(12801);
    assert(!hybridRelay&&!hybridHeatingData.cycle);
    thermostat=true;tick(13000);tick(14800);assert(hybridRelay);
    storage[SEEP_ADDR_DISPLAY_PUMP_ON]=0;tick(14801);assert(!hybridRelay);
    setup();tick(30);tick(1830);normalElement=true;
    storage[SEEP_ADDR_HYBRID_SYSTEM_ENABLED]=0;storage[SEEP_ADDR_DISPLAY_PUMP_ON]=0;tick(1831);
    assert(!hybridRelay&&!elementRelay); // no legacy element pulse before OFF guard
    storage[SEEP_ADDR_DISPLAY_PUMP_ON]=1;applyHeatingAuxiliaryOutputs();
    assert(elementRelay&&!hybridRelay); // existing non-hybrid element behaviour
    setup();storage[SEEP_ADDR_HEATING_CURVE]=1;
    UserParameters[ADDRESS_HEATING_SET_TEMPERATURE-START_ADDRESS_USER_PARAMETERS][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP]=45;
    UserParameters[ADDRESS_SET_MODE-START_ADDRESS_USER_PARAMETERS][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP]=1;
    temperature=390;tick(30);tick(1830);assert(hybridRelay);
    temperature=440;tick(1840);assert(hybridRelay);
    temperature=450;tick(1850);assert(!hybridRelay);
    setup();testMode=true;tick(30);assert(hybridRelay); // explicit test override preserved
    applySetting(ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES,30);
    assert(storage[236]==31);uint32_t before=writes;
    applySetting(ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES,30);assert(writes==before);
    applySetting(ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES,121);assert(writes==before);
    applySetting(ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES,120);assert(storage[236]==121);
    setup();storage[SEEP_ADDR_HYBRID_HEATING_DELAY_MINUTES]=0;
    tick(30);tick(1830);assert(!hybridRelay);tick(3630);assert(hybridRelay); // unconfigured default = 60 minutes
    setup();applySetting(ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES,0);
    assert(storage[236]==1);tick(30);assert(hybridRelay); // explicit zero is distinct from legacy uninitialized zero
    setup();hybridRelay=true;circulation_pump_data.state=CIRCULATION_PUMP_OFF;
    circulationSeconds=UINT32_MAX;CIRCULATION_PUMP_Tasks();
    assert(!circulationRelay&&circulationSeconds==0); // periodic run cannot override hybrid
    circulationRelay=true;circulation_pump_data.state=CIRCULATION_PUMP_TOO_LONG_OFF;
    CIRCULATION_PUMP_Tasks();assert(!circulationRelay);
    hybridRelay=false;elementRelay=true;storage[SEEP_ADDR_HYBRID_SYSTEM_ENABLED_ON_HEATING_ELEMENT_RELAIS]=1;
    circulationSeconds=UINT32_MAX;CIRCULATION_PUMP_Tasks();assert(!circulationRelay);
    elementRelay=false;thermostat=false;circulationSeconds=UINT32_MAX;
    CIRCULATION_PUMP_Tasks();assert(circulationRelay); // legacy periodic run still works after release
    puts("Actual controller/output adapter: both relay routes, legacy isolation, OFF/EVU/thermostat, DHW, stale ADC, live curve target, idempotent setting: PASS");
}
