#include "s2_test_messages.h"
#include "files/cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static S2_TEST_MESSAGES context;
static unsigned sequence;
static bool entropyFails;
static bool randomBytes(void *u,uint8_t *p,size_t n) {
    size_t i;(void)u;if(entropyFails)return false;
    for(i=0;i<n;i++)p[i]=(uint8_t)(sequence+i);sequence++;return true;
}
static void drain(bool output) {
    const char *p;
    while((p=S2_TEST_Peek(&context))!=NULL) {if(output)puts(p);S2_TEST_Sent(&context);}
}
static bool input(const char *p) {return S2_TEST_Receive(&context,p,strlen(p));}
static const uint8_t testEui[8]={0xfc,0xc2,0x3d,0xff,0xfe,0x58,0x47,0x93};
static void deviceIdentityTests(void) {
    char resource[65],serial[24];
    uint8_t invalid[8]={0},other[8];
    assert(!S2_TEST_StartDevice(&context,NULL,2000022u,randomBytes));
    assert(!S2_TEST_StartDevice(&context,invalid,2000022u,randomBytes));
    memset(invalid,255,8);assert(!S2_TEST_StartDevice(&context,invalid,2000022u,randomBytes));
    assert(S2_TEST_StartDevice(&context,testEui,2000022u,randomBytes));
    assert(!strcmp(context.resource,"tulip-connect-fcc23dfffe584793"));
    strcpy(resource,context.resource);strcpy(serial,context.serial);drain(false);
    assert(input("{\"message_type\":\"Handshake\",\"message_id\":\"cem-identity-1\",\"role\":\"CEM\"}"));drain(false);
    assert(input("{\"message_type\":\"HandshakeResponse\",\"message_id\":\"cem-identity-2\",\"selected_protocol_version\":\"v1.0.0\"}"));
    S2_TEST_Sent(&context); /* HandshakeResponse acknowledgement before details. */
    const char *wire=S2_TEST_Peek(&context);assert(wire&&strlen(wire)<S2_TEST_OUTPUT_MAX);
    cJSON *j=cJSON_Parse(wire);assert(j);
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(j,"serial_number")->valuestring,"FC:C2:3D:FF:FE:58:47:93"));
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(j,"firmware_version")->valuestring,"2.0.22"));
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(j,"resource_id")->valuestring,resource));
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(j,"manufacturer")->valuestring,"Tulip"));
    assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(j,"available_control_types"))==1);
    assert(!strcmp(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j,"available_control_types"),0)->valuestring,"NOT_CONTROLABLE"));
    cJSON_Delete(j);S2_TEST_Reset(&context);
    /* Reconnect/firmware update preserves hardware resource identity. */
    assert(S2_TEST_StartDevice(&context,testEui,UINT32_MAX,randomBytes));
    assert(!strcmp(context.resource,resource)&&!strcmp(context.serial,serial));
    assert(!strcmp(context.firmware,"4294.967.295"));
    memcpy(other,testEui,8);other[7]++;
    assert(S2_TEST_StartDevice(&context,other,1002003u,randomBytes));
    assert(strcmp(context.resource,resource)&&!strcmp(context.firmware,"1.2.3"));
    S2_TEST_Reset(&context);
}
int main(int argc,char **argv) {
    char line[2048];(void)argv;
    assert(S2_TEST_Start(&context,"simulated-test-resource",randomBytes));
    if(argc>1) {
        bool noMeter=strstr(argv[1],"no-meter")!=NULL;
        assert(strstr(argv[1],"connect")?S2_TEST_StartConnectDevice(&context,testEui,2000022u,randomBytes):S2_TEST_StartDevice(&context,testEui,2000022u,randomBytes));
        drain(true);puts("#READY");fflush(stdout);
        while(fgets(line,sizeof(line),stdin)) {
            if(!input(line))return 2;
            if(!noMeter&&context.selected&&context.detailsAck&&!context.measurementId[0])
                assert(S2_TEST_PowerMeasurement(&context,"2026-11-12T12:00:00Z",12345u));
            drain(true);
            if(context.handshakeAck&&context.detailsAck&&(context.measurementAck||noMeter)&&context.selected&&context.rejectedControl)puts("#PASS");
            puts("#READY");fflush(stdout);
        }
        return 0;
    }
    deviceIdentityTests();
    assert(S2_TEST_Start(&context,"simulated-test-resource",randomBytes));
    assert(strstr(S2_TEST_Peek(&context),"\"role\":\"RM\""));drain(false);
    assert(input("{\"message_type\":\"Handshake\",\"message_id\":\"cem-01\",\"role\":\"CEM\"}"));
    assert(strstr(S2_TEST_Peek(&context),"\"status\":\"OK\""));drain(false);
    assert(input("{\"message_type\":\"HandshakeResponse\",\"message_id\":\"cem-02\",\"selected_protocol_version\":\"v1.0.0\"}"));
    assert(context.negotiated&&context.count==2);drain(false);
    assert(input("{\"message_type\":\"SelectControlType\",\"message_id\":\"cem-03\",\"control_type\":\"FILL_RATE_BASED_CONTROL\"}"));
    assert(!context.selected&&context.rejectedControl&&context.rejected==1&&strstr(S2_TEST_Peek(&context),"INVALID_CONTENT"));drain(false);
    assert(input("{\"message_type\":\"SelectControlType\",\"message_id\":\"cem-04\",\"control_type\":\"NOT_CONTROLABLE\"}"));assert(context.selected);drain(false);
    assert(input("{\"message_type\":\"ReceptionStatus\",\"subject_message_id\":\"unrelated-id\",\"status\":\"OK\"}"));assert(context.count==0);
    assert(!input("{\"message_type\":\"Handshake\",\"message_type\":\"SelectControlType\"}"));assert(context.failed);
    assert(S2_TEST_Start(&context,"test-rm",randomBytes));drain(false);
    assert(!input("{\"message_type\":\"Handshake\",\"message_id\":\"bad\\u0000id\",\"role\":\"CEM\"}"));
    assert(S2_TEST_Start(&context,"test-rm",randomBytes));drain(false);
    assert(input("{\"message_type\":\"HandshakeResponse\",\"message_id\":\"cem-05\",\"selected_protocol_version\":\"v1.0.0\"}"));assert(!context.negotiated);drain(false);
    for(unsigned i=0;i<S2_TEST_QUEUE_DEPTH;i++)assert(input("{\"message_type\":\"Unknown\",\"message_id\":\"cem-06\"}"));
    assert(!input("{\"message_type\":\"Unknown\",\"message_id\":\"cem-06\"}"));assert(context.failed);
    /* Real meter updates retain correlation and support repeated measurements. */
    assert(S2_TEST_Start(&context,"meter-test",randomBytes));drain(false);
    context.negotiated=true;
    assert(S2_TEST_PowerMeasurement(&context,"2026-11-24T12:00:00Z",12345u));
    assert(strstr(S2_TEST_Peek(&context),"1234.5"));
    assert(!S2_TEST_PowerMeasurement(&context,"2026-11-24T12:00:01Z",1u));
    char ack[256],oldId[37];strcpy(oldId,context.measurementId);drain(false);
    snprintf(ack,sizeof(ack),"{\"message_type\":\"ReceptionStatus\",\"subject_message_id\":\"%s\",\"status\":\"OK\"}",oldId);
    assert(input(ack)&&context.measurementAck);
    assert(S2_TEST_PowerMeasurement(&context,"2026-11-24T12:00:30Z",0));
    assert(strstr(S2_TEST_Peek(&context),"\"value\":0.0"));
    assert(strcmp(oldId,context.measurementId));
    assert(input(ack)&&!context.measurementAck); /* Old ACK cannot acknowledge the new sample. */
    {
        const uint8_t eui[8]={0xfc,0xc2,0x3d,0xff,0xfe,0x58,0x47,0x93};
        assert(S2_TEST_StartConnectDevice(&context,eui,2001001u,randomBytes));
        assert(context.negotiated&&context.count==1&&strstr(S2_TEST_Peek(&context),"ResourceManagerDetails"));
        assert(!strstr(S2_TEST_Peek(&context),"Handshake"));drain(false);
    }
    entropyFails=true;assert(!S2_TEST_Start(&context,"test-rm",randomBytes));entropyFails=false;
    S2_TEST_Reset(&context);for(size_t i=0;i<sizeof(context);i++)assert(((uint8_t*)&context)[i]==0);
    puts("Diagnostic S2 message validation, state order, no acknowledgement loop, control rejection, queue bounds and entropy failure passed.");return 0;
}
