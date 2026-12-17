
static void volatileReset(void){S2_PAIR_Clear(&pair);memset(&receipt,0,sizeof(receipt));ioState=IDLE;loaded=queued=active=hold=dirty=registered=cancelCleanup=unpairLegacy=priorHold=window=false;revision=ackRevision=phaseAt=operationAt=pollAt=windowAt=0;strcpy(state,"idle");strcpy(error,"none");}
static cJSON *command(const char *action,unsigned serial){char text[1024];snprintf(text,sizeof(text),"{\"schema\":4,\"request_id\":\"%08x-1111-4111-8111-111111111111\",\"serial\":%u,\"expires_at\":%u,\"action\":\"%s\",\"pairing_url\":\"%s\",\"network\":\"%s\",\"ipv4_override\":\"\",\"node_id\":\"%s\",\"pairing_code\":\"%s\"}",serial,serial,utc+300,action,!strcmp(action,"cancel")?"":"https://cem.local/pairing/",!strcmp(action,"cancel")?"":"LAN",!strcmp(action,"prepare")?"22222222-2222-4222-8222-222222222222":"",!strcmp(action,"pair")?"Room-A1b2C3":"");return cJSON_Parse(text);}
static cJSON *status(void){char text[2048];uint32_t rev;assert(APP_S2_PAIRING_Status(text,sizeof(text),&rev));assert(!strstr(text,"A1b2C3"));cJSON *j=cJSON_Parse(text);unsigned n=0;for(cJSON *v=j->child;v;v=v->next)n++;assert(n==13);return j;}
static void untilDone(void){for(unsigned i=0;i<100&&APP_S2_PAIRING_BlocksSession();i++){simulatedMs++;APP_S2_PAIRING_Tasks();}assert(!APP_S2_PAIRING_BlocksSession());}
int main(void){static APP_S2_SESSION_WORKSPACE w;reset();buffered=true;APP_S2_PAIRING_Initialize(&w);
 cJSON *j=command("inspect",1);assert(APP_S2_PAIRING_Accept(j));assert(APP_S2_PAIRING_BlocksSession()&&stops==1);unsigned count=writes;
 assert(APP_S2_PAIRING_Accept(j)&&writes==count);untilDone();assert(!strcmp(state,"inspected")&&httpRequests==3&&pair.nodeCount==1);assert(APP_S2_PAIRING_StatusPending());
 cJSON *report=status();assert(!strcmp(cJSON_GetObjectItem(report,"pairing_url")->valuestring,"https://cem.local/pairing/"));assert(!strcmp(cJSON_GetObjectItem(report,"network")->valuestring,"LAN"));cJSON_Delete(report);
 uint32_t snapshot;char wire[2048];assert(APP_S2_PAIRING_Status(wire,sizeof(wire),&snapshot));APP_S2_PAIRING_StatusAck(snapshot);assert(!APP_S2_PAIRING_StatusPending());
 count=writes;assert(APP_S2_PAIRING_Accept(j)&&writes==count&&!APP_S2_PAIRING_BlocksSession());cJSON_Delete(j);
 simulatedMs+=5000;assert(APP_S2_PAIRING_PollDue());APP_S2_PAIRING_Polled();assert(!APP_S2_PAIRING_PollDue());
 j=command("prepare",2);assert(APP_S2_PAIRING_Accept(j));cJSON_Delete(j);untilDone();assert(!strcmp(state,"prepared"));
 j=command("cancel",3);assert(APP_S2_PAIRING_Accept(j));cJSON_Delete(j);untilDone();assert(cancels==1&&!strcmp(state,"cancelled"));report=status();assert(!strcmp(cJSON_GetObjectItem(report,"pairing_url")->valuestring,""));cJSON_Delete(report);
 endpointPresent=true;
 j=command("pair",4);assert(APP_S2_PAIRING_Accept(j)&&APP_S2_PAIRING_BlocksSession());cJSON_Delete(j);
 j=command("cancel",5);assert(APP_S2_PAIRING_Accept(j)&&!APP_S2_PAIRING_BlocksSession()&&endpointPresent);cJSON_Delete(j);
 j=command("pair",6);assert(APP_S2_PAIRING_Accept(j)&&queued&&pair.token[0]);count=randomCalls;powerCycle();volatileReset();APP_S2_PAIRING_Initialize(&w);
 assert(!strcmp(state,"interrupted")&&APP_S2_PAIRING_BlocksSession()&&!pair.token[0]);report=status();assert(cJSON_GetObjectItem(report,"serial")->valueint==6&&!strcmp(cJSON_GetObjectItem(report,"pairing_url")->valuestring,"")&&!strcmp(cJSON_GetObjectItem(report,"network")->valuestring,""));cJSON_Delete(report);
 utc+=1000;count=writes;assert(APP_S2_PAIRING_Accept(j)&&writes==count&&!queued&&!active);cJSON_Delete(j);
 puts("PASS: actual pairing task ownership, exact 13-key public status, replay without writes, fast poll window, protocol cancel, durable reboot interruption and no code replay.");return 0;}
