static void drain(void) {
    unsigned i;for(i=0;loggingTransmitBusy();i++) {
        now++;loggingNetworkTasks();if(pending>19)pending-=19;else pending=0;
        assert(!loggingIoFailed());assert(i<100000);
    }
    wire[wireLength]=0;assert(loggingTx.state==LOG_TX_DONE);
}
static void emit(const char *name) {
    printf("%s ",name);for(size_t i=0;i<wireLength;i++)printf("%02x",(unsigned char)wire[i]);putchar('\n');wireLength=0;pending=0;
}
static void response(const char *s) {
    strcpy(input,s);inputLength=strlen(input);inputOffset=0;resetRxBuffer();loggingFault=false;connected=true;resetPeer=false;
    guardedRx.guard=0x12345678;
    for(unsigned i=0;i<5000;i++) {
        now++;
        if(readServerResponseDone()||loggingIoFailed())break;
        if(inputOffset==inputLength)connected=false;
    }
    assert(guardedRx.guard==0x12345678);
}
int main(void) {
    char method[]="POST",path[]="api/v1/log";
    mask=0xfffe;memset(builds,0,sizeof(builds));
    assert(TULIP_REQUEST_TESTER(method,path));drain();
    for(unsigned i=0;i<17;i++)assert(builds[i]==1);
    emit("REALTIME_HEX");
    mask=0xffff;memset(builds,0,sizeof(builds));assert(TULIP_REQUEST_TESTER(method,path));drain();emit("UNKNOWN_HEX");
    assert(builds[0]==1&&builds[1]==1);for(unsigned i=2;i<17;i++)assert(!builds[i]);
    mask=0;memset(builds,0,sizeof(builds));assert(TULIP_REQUEST_TESTER(method,path));drain();emit("ALONE_HEX");
    mask=0x8008;memset(builds,0,sizeof(builds));assert(TULIP_REQUEST_TESTER(method,path));drain();emit("SPARSE_HEX");
    assert(getUpdateSettingsFromServer());drain();emit("GET_HEX");
    for(unsigned i=0;i<4096;i++)ee[i]=(uint16_t)(i+1000);
    assert(sendUpdatedSettingsList());drain();emit("SETTINGS_HEX");
    response("HTTP/1.1 200 OK\r\ncontent-length: 25\r\n\r\n{\"update_settings\":false}");
    assert(!loggingIoFailed()&&loggingRxComplete&&!areUpdateSettingsAvailable());
    response("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\n{}\r\n0\r\n\r\n");assert(!loggingIoFailed()&&buffer_len==2);
    response("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n{}");assert(loggingIoFailed());
    response("HTTP/1.1 503 Error\r\nContent-Length: 2\r\n\r\n{}");assert(loggingIoFailed());
    {
        char original[37];strcpy(original,realtimeUploadId);
        strcpy(NTP_TIME_BUFFER,"2026-11-12 12:01:00");mask=2;loggingFault=false;
        assert(TULIP_REQUEST_TESTER(method,path));drain();emit("RETRY_HEX");
        assert(!strcmp(original,realtimeUploadId));
        const char body[]="{\"update_settings\":true,\"unregistered_devices\":[{\"type\":\"heatpump\",\"hardware_id\":\"SYNTHETIC-W-2\"}]}";
        char reply[512];snprintf(reply,sizeof(reply),"HTTP/1.1 200 OK\r\nContent-Length: %u\r\n\r\n%s",(unsigned)strlen(body),body);
        consoleText[0]=0;response(reply);assert(areUpdateSettingsAvailable()&&!loggingIoFailed()&&!realtimeIdentityActive);
        assert(strstr(consoleText,"Logging accepted; unregistered heatpump: SYNTHETIC-W-2"));
        assert(getUpdateSettingsFromServer());drain();emit("AFTER_PARTIAL_GET_HEX");
        assert(TULIP_REQUEST_TESTER(method,path));drain();emit("NEXT_CYCLE_HEX");
        assert(strcmp(original,realtimeUploadId));
        response("HTTP/1.1 204 No Content\r\n\r\n");assert(!areUpdateSettingsAvailable()&&!realtimeIdentityActive);
        randomFails=true;assert(TULIP_REQUEST_TESTER(method,path));drain();emit("LEGACY_UPLOAD_HEX");
        assert(!realtimeUploadId[0]);randomFails=false;
    }
    {
        const char body[]="{\"message\":\"Heat pump SYNTHETIC-W-2 not found\",\"errors\":{\"devices.2.hardware_id\":[\"PRIVATE_REJECTED_VALUE\"]}}";
        char reply[512];snprintf(reply,sizeof(reply),"HTTP/1.1 422 Unprocessable Content\r\nContent-Length: %u\r\n\r\n%s",(unsigned)strlen(body),body);
        loggingRequestKind=LOG_REQUEST_REALTIME;consoleText[0]=0;response(reply);
        assert(loggingIoFailed()&&strstr(consoleText,"request=POST combined_log"));
        assert(strstr(consoleText,"SYNTHETIC-W-2")&&strstr(consoleText,"devices.2.hardware_id"));
        assert(!strstr(consoleText,"PRIVATE_REJECTED_VALUE"));
        loggingRequestKind=LOG_REQUEST_PAIRING;consoleText[0]=0;response(reply);
        assert(loggingIoFailed()&&strstr(consoleText,"POST pairing-status")&&!strstr(consoleText,"SYNTHETIC-W-2"));
    }
    response("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}");assert(!loggingIoFailed());assert(!parse_modbus_settings()&&loggingIoFailed()&&applied==0);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0x0305\",\"value\":\"65535\"},{\"modbus_address\":\"0x0306\",\"value\":\"nonsense\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&loggingIoFailed()&&applied==0);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0x0305\",\"value\":\"-5\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&applied==1&&lastAddress==0x0305&&lastValue==65531);
    strcpy(readBuffer,"{\"settings_updates\":[]}trailing");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&loggingIoFailed()&&applied==1);
    memset(readBuffer,'[',32);memset(readBuffer+32,']',32);readBuffer[64]=0;buffer_len=64;loggingFault=false;
    assert(!parse_modbus_settings()&&loggingIoFailed()&&applied==1);
    installationReportEnabled=true;assert(sendUpdatedSettingsList());drain();emit("CONFIGURED_HEX");
    ee[SEEP_ADDR_HYBRID_HEATING_DELAY_MINUTES]=1;
    assert(sendUpdatedSettingsList());drain();emit("HYBRID_ZERO_HEX");
    ee[SEEP_ADDR_HYBRID_HEATING_DELAY_MINUTES]=121;
    assert(sendUpdatedSettingsList());drain();emit("HYBRID_MAX_HEX");
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC030\",\"value\":\"200\"},{\"modbus_address\":\"0xC031\",\"value\":\"80\"},{\"modbus_address\":\"0xC032\",\"value\":\"1\"},{\"modbus_address\":\"0xC033\",\"value\":\"3\"},{\"modbus_address\":\"0xC034\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&installationApplies==1&&applied==1);
    assert(installed.litres==200&&installed.thermal100W==80&&installed.phases==1&&installed.flags==3);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC030\",\"value\":\"200\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&installationApplies==1&&applied==1);
    installationApplyFails=true;
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC030\",\"value\":\"200\"},{\"modbus_address\":\"0xC031\",\"value\":\"80\"},{\"modbus_address\":\"0xC032\",\"value\":\"1\"},{\"modbus_address\":\"0xC033\",\"value\":\"3\"},{\"modbus_address\":\"0xC034\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&installationApplies==1&&applied==1);
    installationApplyFails=false;
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC035\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&installed.enabled==1&&installed.litres==200&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC030\",\"value\":\"300\"},{\"modbus_address\":\"0xC031\",\"value\":\"90\"},{\"modbus_address\":\"0xC032\",\"value\":\"3\"},{\"modbus_address\":\"0xC033\",\"value\":\"3\"},{\"modbus_address\":\"0xC034\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&installed.enabled==1&&installed.litres==300);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC035\",\"value\":\"0\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&!installed.enabled&&installed.litres==300&&installed.thermal100W==90&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC035\",\"value\":\"1\"},{\"modbus_address\":\"0xC035\",\"value\":\"0\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&!installed.enabled&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC030\",\"value\":\"400\"},{\"modbus_address\":\"0xC035\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&installed.litres==300&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC036\",\"value\":\"1\"}]}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[],\"s2_connection\":{}}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&endpointApplies==1&&applied==1);
    endpointApplyFails=true;
    strcpy(readBuffer,"{\"settings_updates\":[],\"s2_connection\":{}}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&endpointApplies==1&&applied==1);
    endpointApplyFails=false;
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC035\",\"value\":\"1\"}],\"s2_connection\":{}}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&endpointApplies==1&&applied==1);
    strcpy(readBuffer,"{\"settings_updates\":[],\"s2_pairing\":{\"pairing_code\":\"SYNTHETIC\"}}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(parse_modbus_settings()&&loggingPairingCommand()&&!loggingPairingCommand()&&applied==1&&!readBuffer[0]&&buffer_len==0);
    strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC035\",\"value\":\"1\"}],\"s2_pairing\":{}}");buffer_len=strlen(readBuffer);loggingFault=false;
    assert(!parse_modbus_settings()&&applied==1&&!installed.enabled);
    {
        unsigned before=applied;
        const char *invalid[]={"121","1440","65535","-1","30.5"};
        for(unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);i++) {
            snprintf(readBuffer,sizeof(guardedRx.bytes),"{\"settings_updates\":[{\"modbus_address\":\"0x305\",\"value\":\"1\"},{\"modbus_address\":\"0xC025\",\"value\":\"%s\"}]}",invalid[i]);
            buffer_len=strlen(readBuffer);loggingFault=false;
            assert(!parse_modbus_settings()&&applied==before);
        }
        strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC025\",\"value\":\"120\"}]}");
        buffer_len=strlen(readBuffer);loggingFault=false;
        assert(parse_modbus_settings()&&applied==before+1&&lastAddress==0xC025&&lastValue==120);
        strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0xC025\",\"value\":\"0\"}]}");
        buffer_len=strlen(readBuffer);loggingFault=false;
        assert(parse_modbus_settings()&&applied==before+2&&lastAddress==0xC025&&lastValue==0);
    }
    puts("Actual logging producers/receiver: 17-device paced upload, settings order, short writes/backpressure, framed replies and atomic batch validation passed.");return 0;
}
