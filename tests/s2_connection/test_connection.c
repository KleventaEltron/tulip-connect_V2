#include "s2_connection.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "test_hash.h"
static uint8_t memory[2][S2_CONNECTION_RECORD_SIZE];static int budget=-1,writes;
static bool readData(void *u,unsigned slot,size_t offset,void *p,size_t n){(void)u;assert(slot<2&&offset+n<=sizeof(memory[0]));memcpy(p,memory[slot]+offset,n);return true;}
static bool writeData(void *u,unsigned slot,size_t offset,const void *p,size_t n){size_t i;(void)u;assert(slot<2&&offset+n<=sizeof(memory[0]));for(i=0;i<n;i++){if(budget==0)return false;if(budget>0)budget--;memory[slot][offset+i]=((const uint8_t*)p)[i];writes++;}return true;}
static bool syncData(void *u){(void)u;return budget!=0;}
static bool trust(const uint8_t *p,size_t n){return p[0]==0x30&&n>=64;}
int main(void){
 S2_CONNECTION_VALUES v,changed;S2_CONNECTION_STORE s,reboot;S2_INSTALLATION_IO io={0,readData,writeData,syncData};S2_CONNECTION_CRYPTO crypto={testHash,trust};
 cJSON *j;char line[4096];static uint8_t backup[2][S2_CONNECTION_RECORD_SIZE];int count=0;
 memset(memory,255,sizeof(memory));assert(S2_CONNECTION_Load(&s,&io,&crypto)&&s.active<0&&writes==0);
 while(fgets(line,sizeof(line),stdin)){
  j=cJSON_Parse(line);assert(j);cJSON *expected=cJSON_GetObjectItemCaseSensitive(j,"valid");cJSON *body=cJSON_GetObjectItemCaseSensitive(j,"body");
  bool ok=S2_CONNECTION_Parse(body,&crypto,&v);assert(ok==cJSON_IsTrue(expected));
  if(ok){
   for(unsigned i=0;i<32;i++)printf("%02x",v.digest[i]);putchar('\n');
   if(count++==0){assert(S2_CONNECTION_Save(&s,&v));int before=writes;assert(S2_CONNECTION_Save(&s,&v)&&writes==before);
    assert(S2_CONNECTION_Load(&reboot,&io,&crypto)&&!strcmp(reboot.value.host,v.host));
    assert(S2_CONNECTION_MarkSeeded(&s));changed=v;changed.request[0]^=1;
    assert(S2_CONNECTION_Save(&s,&changed)&&s.value.seeded&&!memcmp(s.value.epoch,v.request,16));
    changed.reset=true;assert(!S2_CONNECTION_Save(&s,&changed)); /* Same ID, changed private request. */
    changed.request[0]^=2;assert(S2_CONNECTION_Save(&s,&changed)&&!s.value.seeded&&memcmp(s.value.epoch,v.request,16));
    assert(S2_CONNECTION_MarkSeeded(&s));memcpy(backup,memory,sizeof(memory));
    changed.request[0]^=4;strcpy(changed.host,"other.example.local");
    /* Reparse to compute correct public digest for a changed endpoint. */
    cJSON_ReplaceItemInObject(body,"host",cJSON_CreateString("other.example.local"));
    cJSON_ReplaceItemInObject(body,"request_id",cJSON_CreateString("10112233-4455-4677-8899-aabbccddeeff"));
    assert(S2_CONNECTION_Parse(body,&crypto,&changed));
    for(int cut=0;cut<=(int)S2_CONNECTION_RECORD_SIZE+4;cut++){
     memcpy(memory,backup,sizeof(memory));budget=-1;assert(S2_CONNECTION_Load(&s,&io,&crypto));budget=cut;
     (void)S2_CONNECTION_Save(&s,&changed);budget=-1;assert(S2_CONNECTION_Load(&reboot,&io,&crypto)&&reboot.active>=0);
     assert(!strcmp(reboot.value.host,v.host)||!strcmp(reboot.value.host,changed.host));
    }
   }
  }
  cJSON_Delete(j);
 }
 assert(count);puts("Endpoint parsing, real SHA256, request idempotence, pairing epochs and interrupted journal writes passed.");return 0;
}
