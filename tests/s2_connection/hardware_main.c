int main(void) {
 char line[4096];cJSON *j;S2_SESSION_TOKENS saved,rotated={0};uint16_t report[26];unsigned before;
 assert(fgets(line,sizeof(line),stdin));j=cJSON_Parse(line);assert(j);reset();buffered=true;
 assert(S2_CONNECTION_EnsureLoaded()&&!S2_CONNECTION_Current());
 assert(S2_CONNECTION_ApplyJson(j));S2_CONNECTION_Report(report);assert(report[0]==S2_INSTALLATION_OK&&report[25]==2);
 assert(S2_CONNECTION_PrepareTokens());S2_CONNECTION_Report(report);assert(report[25]==1);
 printf("PORTAL_REPORT26 ");for(unsigned i=0;i<26;i++)printf("%u,",report[i]);putchar('\n');
 assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK);
 assert(!strcmp(saved.token[0],cJSON_GetObjectItem(j,"initial_access_token")->valuestring));
 rotated.count=1;strcpy(rotated.token[0],"rotated-credential");assert(S2_TOKEN_STORE_Persist((void*)S2_CONNECTION_Tokens(),&rotated));
 before=writes;assert(S2_CONNECTION_ApplyJson(j)&&S2_CONNECTION_PrepareTokens()&&writes==before);
 assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK&&!strcmp(saved.token[0],"rotated-credential"));
 /* Reboot: pairing readiness is revalidated without reseeding or extra writes. */
 loaded=attempted=tokenReady=prepareAttempted=false;pairingState=0;powerCycle();
 assert(S2_CONNECTION_EnsureLoaded()&&S2_CONNECTION_PrepareTokens()&&writes==before);
 assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK&&!strcmp(saved.token[0],"rotated-credential"));
 cJSON_ReplaceItemInObject(j,"request_id",cJSON_CreateString("10112233-4455-4677-8899-aabbccddeeff"));
 assert(S2_CONNECTION_ApplyJson(j)&&!S2_CONNECTION_Tokens());assert(S2_CONNECTION_PrepareTokens());
 assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK&&!strcmp(saved.token[0],"rotated-credential"));
 /* Changed destination binds to NEW credentials, never the rotated old-CEM set. */
 cJSON_ReplaceItemInObject(j,"request_id",cJSON_CreateString("20112233-4455-4677-8899-aabbccddeeff"));
 cJSON_ReplaceItemInObject(j,"port",cJSON_CreateNumber(9443));
 assert(S2_CONNECTION_ApplyJson(j)&&S2_CONNECTION_PrepareTokens());
 assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK&&!strcmp(saved.token[0],cJSON_GetObjectItem(j,"initial_access_token")->valuestring));
 assert(S2_TOKEN_STORE_Persist((void*)S2_CONNECTION_Tokens(),&rotated));
 cJSON_ReplaceItemInObject(j,"request_id",cJSON_CreateString("30112233-4455-4677-8899-aabbccddeeff"));
 cJSON_ReplaceItemInObject(j,"reset_pairing",cJSON_CreateBool(1));
 assert(S2_CONNECTION_ApplyJson(j)&&S2_CONNECTION_PrepareTokens());
 assert(S2_TOKEN_STORE_Persist((void*)S2_CONNECTION_Tokens(),&rotated));before=writes;
 assert(S2_CONNECTION_ApplyJson(j)&&S2_CONNECTION_PrepareTokens()&&writes==before);
 /* Corrupt already-seeded records: boot blocks, no automatic bootstrap resets. */
 cache[1024+559]^=1;cache[2048+559]^=1;memcpy(disk,cache,sizeof(disk));powerCycle();
 loaded=attempted=tokenReady=prepareAttempted=false;pairingState=0;
 assert(S2_CONNECTION_EnsureLoaded());before=writes;assert(!S2_CONNECTION_PrepareTokens()&&writes==before);
 ticks+=(uint64_t)hz*61;assert(!S2_CONNECTION_PrepareTokens()&&writes==before);
 cJSON_ReplaceItemInObject(j,"request_id",cJSON_CreateString("40112233-4455-4677-8899-aabbccddeeff"));
 assert(S2_CONNECTION_ApplyJson(j)&&S2_CONNECTION_PrepareTokens());
 S2_CONNECTION_Report(report);assert(report[0]==S2_INSTALLATION_OK&&report[25]==1&&report[1]==0x1140);
 assert(cache[0]==255&&cache[256]==255&&cache[303]==255&&cache[1020]==255&&cache[3788]==255);
 {
  uint8_t request[16]={0x55},root[32],rawToken[160];char pairToken[217];
  memset(root,0x42,sizeof(root));memset(rawToken,0x74,sizeof(rawToken));S2_CONNECTION_Base64(rawToken,sizeof(rawToken),pairToken);
  assert(S2_CONNECTION_AdoptPair(request,"paired.local",8443,"/sessions/v1",0x01020304,"11111111-1111-4111-8111-111111111111","22222222-2222-4222-8222-222222222222",pairToken,false,root,root,"https://pairing.local/pairing/"));
  assert(S2_CONNECTION_Current()->trustMode==1&&!memcmp(S2_CONNECTION_Current()->ca,root,32));
  powerCycle();loaded=attempted=tokenReady=prepareAttempted=false;
  assert(S2_CONNECTION_EnsureLoaded()&&S2_CONNECTION_PrepareTokens());
  assert(S2_TOKEN_STORE_Load((S2_TOKEN_STORE*)S2_CONNECTION_Tokens(),&saved)==S2_TOKEN_STORE_OK&&!strcmp(saved.token[0],pairToken));
  assert(!strcmp((const char*)S2_CONNECTION_Current()->ca+32,"https://pairing.local/pairing/"));
  assert(S2_CONNECTION_Unpaired());powerCycle();loaded=attempted=tokenReady=prepareAttempted=false;
  assert(S2_CONNECTION_EnsureLoaded()&&!S2_CONNECTION_Current()&&!S2_CONNECTION_PrepareTokens());
  for(unsigned i=0;i<S2_TOKEN_STORE_SLOT_SIZE;i++)assert(cache[1024+i]==255&&cache[2048+i]==255);
  before=writes;assert(S2_CONNECTION_Unpaired()&&writes==before);
 }
 cJSON_Delete(j);puts("Endpoint hardware facade: reboot/retry preserve rotated tokens; destination/reset epochs isolate credentials; seeded corruption blocks; explicit reset recovers; report readiness and write boundaries passed.");return 0;
}
