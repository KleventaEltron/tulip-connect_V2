#include "app_s2_comm_test.h"
#include "files/s2/s2_comm_test_config.h"
#if TULIP_S2_COMM_TEST_ENABLE
#include "app_s2_session_tasks.h"
#include "app_s2_pairing_tasks.h"
#include "files/s2/s2_test_messages.h"
#include "files/s2/s2_token_store_same54.h"
#include "files/crypto_random.h"
#include "files/network_manager.h"
#include "files/i2c/mac.h"
#include "user.h"
#include "definitions.h"
#include "files/s2/s2_power.h"
#include "files/s2/s2_frbc.h"
#include "files/s2/s2_installation_same54.h"
#include "files/s2/s2_connection_same54.h"
#include "files/heating_mode.h"
#include "files/modbus/heatpump.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static APP_S2_SESSION_WORKSPACE work;
static S2_TEST_MESSAGES messages;
static uint8_t ownerRequest[16];
static bool armed,running,passed,observerReady,wasEnabled;
static S2_POWER power;
static unsigned meterPhases=TULIP_S2_METER_PHASES;
static S2_FRBC_MODEL thermalModel;
static bool thermalInitialized,thermalReported;
static uint32_t thermalReportMs;
static uint32_t publishedRevision,publishedMs;
static int reportedPowerState=-1;
static uint32_t started, observedPings, observedPongs;
static bool ownerRetry;
static uint32_t ownerRetryAt;
static uint32_t milliseconds(void) {
    uint64_t n=SYS_TIME_Counter64Get();uint32_t hz=SYS_TIME_FrequencyGet();
    return hz?(uint32_t)((n/hz)*1000u+(n%hz)*1000u/hz):0;
}
void APP_S2_COMM_TEST_ObserveHeatingTemperature(int16_t deciC) {
    if(thermalInitialized)
        S2_FRBC_Observe(&thermalModel,deciC,deciC!=TEMPERATURE_ALARM_VALUE,milliseconds());
}
static void reportThermalModel(void) {
    uint32_t now=milliseconds();
    S2_FRBC_SNAPSHOT snapshot;
    if(thermalReported && (uint32_t)(now-thermalReportMs)<30000u)return;
    thermalReported=true;thermalReportMs=now;
    snapshot=S2_FRBC_GetSnapshot(&thermalModel,now);
    SYS_CONSOLE_PRINT("S2 FRBC SHADOW: state=%u temp_deciC=%d temp_valid=%u storage_valid=%u band_valid=%u min_deciC=%d max_deciC=%d fill_permille=%u capacity_Wh=%lu stored_Wh=%lu headroom_Wh=%lu estimated_thermal_W=%lu fill_time_valid=%u estimated_fill_s=%lu; control disabled\r\n",
        (unsigned)snapshot.state,(int)snapshot.temperatureDeciC,(unsigned)snapshot.temperatureAvailable,
        (unsigned)snapshot.storageAvailable,(unsigned)snapshot.bandAvailable,
        (int)snapshot.minimumDeciC,(int)snapshot.maximumDeciC,(unsigned)snapshot.fillPermille,
        (unsigned long)snapshot.capacityWh,(unsigned long)snapshot.storedWh,(unsigned long)snapshot.headroomWh,
        (unsigned long)snapshot.thermalOutputW,(unsigned)snapshot.fillTimeAvailable,(unsigned long)snapshot.estimatedFillSeconds);
}
/* Observe only a complete validated master snapshot; never initiate a read. */
static void powerRead(void *user,uint8_t device,uint16_t first,uint16_t count) {
    (void)user;
    if(device!=1 || first>0x03B3u || (uint32_t)first+count<=0x03BFu)return;
    S2_POWER_Observe(&power,meterPhases,
        PowerConsumption[0x03B3u-START_ADDRESS_POWER_CONSUMPTION][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP],PowerConsumption[0x03B5u-START_ADDRESS_POWER_CONSUMPTION][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP],
        PowerConsumption[0x03B7u-START_ADDRESS_POWER_CONSUMPTION][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP],PowerConsumption[0x03BEu-START_ADDRESS_POWER_CONSUMPTION][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP],
        PowerConsumption[0x03BFu-START_ADDRESS_POWER_CONSUMPTION][PARAMETER_ARRAY_DATA_READ_FROM_HEATPUMP],milliseconds(),TCPIP_SNTP_UTCSecondsGet());
}
static bool beginMessages(void) {
    started=milliseconds();return eui64Filled&&S2_TEST_StartConnectDevice(&messages,eui64,THIS_FIRMWARE_VERSION,TULIP_CryptoRandom);
}
static bool receive(void *u,const char *text,size_t n) {
    (void)u;
    if(!messages.active&&!beginMessages())return false;
    return S2_TEST_Receive(&messages,text,n);
}
static void failed(const char *why) {
    SYS_CONSOLE_PRINT("S2 COMM TEST FAILED: %s\r\n",why);
    APP_S2_SESSION_Stop();S2_TEST_Reset(&messages);running=armed=passed=false;
    observedPings=observedPongs=publishedRevision=publishedMs=0;
    S2_INSTALLATION_SetRuntime(S2_RUNTIME_BLOCKED);
}
static void retryMessageSession(const char *why) {
    failed(why);ownerRetry=true;ownerRetryAt=milliseconds();
    S2_INSTALLATION_SetRuntime(S2_RUNTIME_WAITING);
    SYS_CONSOLE_PRINT("S2 communication retry in 60000 ms; pairing retained\r\n");
}
void APP_S2_COMM_TEST_Initialize(void) {
    const S2_FRBC_CONFIG thermalConfig={TULIP_S2_BUFFER_VOLUME_LITRES,0,0};
    S2_FRBC_Initialize(&thermalModel,&thermalConfig);
    S2_FRBC_SetHeatingBand(&thermalModel,0,0,false);thermalInitialized=true;
    S2_POWER_Initialize(&power);
    observerReady=Heatpump_RegisterReadObserver(powerRead,NULL);
    APP_S2_PAIRING_Initialize(&work);
    armed=false;wasEnabled=false;
    if(!observerReady)SYS_CONSOLE_PRINT("S2 power observer registration failed\r\n");
}
void APP_S2_COMM_TEST_ApplyEnablePolicy(void) {
    if(APP_S2_PAIRING_BlocksSession()){ownerRetry=false;APP_S2_SESSION_Stop();armed=running=passed=wasEnabled=false;return;}
    S2_INSTALLATION_VALUES values;
    const S2_CONNECTION_VALUES *endpoint;
    bool enabled=S2_INSTALLATION_EnsureLoaded()&&S2_INSTALLATION_Current(&values)&&values.enabled==1;
    bool ready=false;
    S2_CONNECTION_EnsureLoaded();endpoint=S2_CONNECTION_Current();
    if(endpoint&&memcmp(ownerRequest,endpoint->request,16)) {
        /* Stop before credentials for a new endpoint/pairing can be prepared. */
        APP_S2_SESSION_Stop();S2_TEST_Reset(&messages);
        armed=running=passed=wasEnabled=false;
        observedPings=observedPongs=publishedRevision=publishedMs=0;
        ownerRetry=false;memcpy(ownerRequest,endpoint->request,16);
    }
    if(endpoint)ready=S2_CONNECTION_PrepareTokens();
    if(!enabled||!ready) {
        ownerRetry=false;
        if(wasEnabled||running||messages.active) {
            APP_S2_SESSION_Stop();S2_TEST_Reset(&messages);S2_POWER_Initialize(&power);
            SYS_CONSOLE_PRINT("S2 communication stopped; commissioning retained\r\n");
        }
        armed=running=passed=wasEnabled=false;
        observedPings=observedPongs=publishedRevision=publishedMs=0;
        reportedPowerState=-1;
        S2_INSTALLATION_SetRuntime(enabled?S2_RUNTIME_BLOCKED:S2_RUNTIME_DISABLED);
        return;
    }
    if(ownerRetry){
        if((uint32_t)(milliseconds()-ownerRetryAt)<60000u)return;
        ownerRetry=false;wasEnabled=false;
    }
    if(!wasEnabled) {
        wasEnabled=true;armed=observerReady;
        S2_INSTALLATION_SetRuntime(observerReady?S2_RUNTIME_WAITING:S2_RUNTIME_BLOCKED);
    }
}
void APP_S2_COMM_TEST_Tasks(void) {
    APP_S2_PAIRING_Tasks();
    int16_t minimum,maximum;
    APP_S2_COMM_TEST_ApplyEnablePolicy();
    S2_INSTALLATION_VALUES installationValues;
    if(S2_INSTALLATION_EnsureLoaded()&&S2_INSTALLATION_Current(&installationValues)) {
        S2_FRBC_SetInstallation(&thermalModel,(installationValues.flags&1u)?installationValues.litres:0u,
            (installationValues.flags&2u)?(uint32_t)installationValues.thermal100W*100u:0u);
        if(meterPhases!=installationValues.phases)S2_POWER_Initialize(&power);
        meterPhases=installationValues.phases;
    }
    bool bandAvailable=HEATING_MODE_GetBufferBand(&minimum,&maximum);
    S2_FRBC_SetHeatingBand(&thermalModel,minimum,maximum,bandAvailable);
    reportThermalModel();
    if(!wasEnabled)return;
    if(armed&&!running) {
        APP_S2_SESSION_CONFIG cfg;char api[128],client[37],server[37];
        const S2_CONNECTION_VALUES *endpoint=S2_CONNECTION_Current();
        int length;
        if(!NETWORK_MANAGER_IsReady()||!S2_TLS_ClockReady()||!eui64Filled)return;
        if(!endpoint||!S2_CONNECTION_Tokens()){failed("connection configuration/pairing unavailable");return;}
        length=snprintf(api,sizeof(api),"https://%s:%u%s",endpoint->host,endpoint->port,endpoint->path);
        if(length<=0||(size_t)length>=sizeof(api)){failed("connection URL bounds");return;}
        S2_CONNECTION_UUID(endpoint->client,client);S2_CONNECTION_UUID(endpoint->server,server);
        memset(&cfg,0,sizeof(cfg));
        cfg.apiBase=api;cfg.clientNodeId=client;cfg.serverNodeId=server;
        cfg.trustMode=endpoint->trustMode;cfg.caDer=endpoint->ca;cfg.caLength=endpoint->caLength;cfg.tokens=S2_CONNECTION_Tokens();
        cfg.text=receive;cfg.ipv4Override=endpoint->ipv4;
        if(!APP_S2_SESSION_Configure(&work,&cfg)) {failed("coordinator configuration");return;}
        running=true;SYS_CONSOLE_PRINT("S2 COMM TEST: starting Tulip NOT_CONTROLABLE resource; identity from EUI-64, optional master outdoor meter\r\n");
    }
    if(!running)return;
    S2_INSTALLATION_SetRuntime(APP_S2_GetStatus().state==APP_S2_WS_OPEN&&messages.detailsAck?S2_RUNTIME_CONNECTED:S2_RUNTIME_WAITING);
    if(APP_S2_SESSION_GetStatus().state==APP_S2_SESSION_BLOCKED) {
        SYS_CONSOLE_PRINT("S2 COMM TEST: coordinator error=%u TLS=%u HTTP=%u\r\n",(unsigned)APP_S2_SESSION_GetStatus().error,(unsigned)APP_S2_SESSION_GetStatus().tlsError,APP_S2_SESSION_GetStatus().httpStatus);
        failed("session blocked");return;
    }
    if(messages.failed) {retryMessageSession("message validation or queue");return;}
    switch(APP_S2_GetStatus().state) {
        case APP_S2_WS_OPEN: {
            const char *out;
            if(work.channel.transport.pingsSent != observedPings) {
                observedPings=work.channel.transport.pingsSent;
                SYS_CONSOLE_PRINT("S2 HEARTBEAT: Ping sent\r\n");
            }
            if(work.channel.transport.pongsMatched != observedPongs) {
                observedPongs=work.channel.transport.pongsMatched;
                SYS_CONSOLE_PRINT("S2 HEARTBEAT: matching Pong received\r\n");
            }
            if(!messages.active&&!beginMessages()) {retryMessageSession("identity or random source");return;}
            {
                uint32_t now=milliseconds();
                S2_POWER_STATE state=S2_POWER_GetState(&power,now);
                if((int)state!=reportedPowerState) {
                    reportedPowerState=(int)state;
                    SYS_CONSOLE_PRINT("S2 master outdoor meter state=%u (0 unavailable,1 valid,2 stale,3 phase unsupported,4 invalid,5 no UTC)\r\n",(unsigned)state);
                }
                if(state==S2_POWER_VALID && messages.detailsAck &&
                   (!messages.measurementId[0]||messages.measurementAck) &&
                   power.revision!=publishedRevision &&
                   (!publishedRevision||(uint32_t)(now-publishedMs)>=S2_POWER_PUBLISH_MS)) {
                    char timestamp[24];time_t utc=(time_t)power.observedUtc;
                    struct tm *tm=gmtime(&utc);
                    if(tm&&strftime(timestamp,sizeof(timestamp),"%Y-%m-%dT%H:%M:%SZ",tm)&&
                       S2_TEST_PowerMeasurement(&messages,timestamp,power.deciwatts)) {
                        publishedRevision=power.revision;publishedMs=now;
                    }
                }
            }
            out=S2_TEST_Peek(&messages);
            if(out) {
                if(APP_S2_SendText(out,strlen(out))!=S2_WS_OK) {retryMessageSession("send queue");return;}
                S2_TEST_Sent(&messages);
            }
            if(!passed&&messages.detailsAck&&messages.count==0) {
                passed=true;SYS_CONSOLE_PRINT("S2 COMM TEST PASS: Connect session, Tulip identity acknowledged; physical control disabled; meter optional; TX=%lu RX=%lu\r\n",(unsigned long)messages.sent,(unsigned long)messages.received);
            }
            if(!passed&&(uint32_t)(milliseconds()-started)>30000u)retryMessageSession("message exchange timeout");
            break;
        }
        default:
            if(messages.active) {
                if(APP_S2_GetStatus().heartbeatTimedOut)
                    SYS_CONSOLE_PRINT("S2 HEARTBEAT: timeout; reconnecting\r\n");
                S2_TEST_Reset(&messages);passed=false;publishedRevision=0;
            }
            observedPings=observedPongs=0;
            break;
    }
}
#else
void APP_S2_COMM_TEST_ApplyEnablePolicy(void) {}
void APP_S2_COMM_TEST_ObserveHeatingTemperature(int16_t deciC) {(void)deciC;}
void APP_S2_COMM_TEST_Initialize(void) {}
void APP_S2_COMM_TEST_Tasks(void) {}
#endif
