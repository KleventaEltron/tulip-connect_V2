#include "s2_pairing.h"
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static bool randomBytes(void *u,uint8_t *out,size_t n){(void)u;for(size_t i=0;i<n;i++)out[i]=(uint8_t)i;return true;}
static bool hmac(const uint8_t *key,size_t kn,const uint8_t *message,size_t mn,uint8_t out[32]){
 BCRYPT_ALG_HANDLE alg=NULL;BCRYPT_HASH_HANDLE h=NULL;DWORD len=0,ret=0;uint8_t *object=NULL;bool ok=false;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,BCRYPT_ALG_HANDLE_HMAC_FLAG)<0)return false;
 if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&len,sizeof(len),&ret,0)<0)goto done;
 object=malloc(len);if(!object)goto done;
 if(BCryptCreateHash(alg,&h,object,len,(PUCHAR)key,(ULONG)kn,0)<0||BCryptHashData(h,(PUCHAR)message,(ULONG)mn,0)<0||BCryptFinishHash(h,out,32,0)<0)goto done;
 ok=true;done:if(h)BCryptDestroyHash(h);if(alg)BCryptCloseAlgorithmProvider(alg,0);free(object);return ok;
}
int main(void){char line[16000];S2_PAIRING p={0};S2_PAIR_COMMAND cmd;S2_PAIR_CRYPTO crypto={NULL,randomBytes,hmac};uint8_t leaf[32],root[32];memset(leaf,0x11,32);memset(root,0x22,32);
 while(fgets(line,sizeof(line),stdin)){
  cJSON *j=cJSON_Parse(line),*o=cJSON_CreateObject();const cJSON *v=cJSON_GetObjectItemCaseSensitive(j,"command");bool ok;
  uint32_t now=(uint32_t)cJSON_GetObjectItemCaseSensitive(j,"now")->valuedouble;
  if(v){ok=S2_PAIR_ParseCommand(v,now,&cmd);if(ok){ok=S2_PAIR_Begin(&p,&cmd,"11111111-1111-4111-8111-111111111111",&crypto);if(ok){const cJSON *f=cJSON_GetObjectItemCaseSensitive(j,"leaf");if(cJSON_IsString(f))for(unsigned i=0;i<32;i++){unsigned v=0;sscanf(f->valuestring+2*i,"%2x",&v);leaf[i]=(uint8_t)v;}f=cJSON_GetObjectItemCaseSensitive(j,"root");if(cJSON_IsString(f))for(unsigned i=0;i<32;i++){unsigned v=0;sscanf(f->valuestring+2*i,"%2x",&v);root[i]=(uint8_t)v;}ok=S2_PAIR_SetPeer(&p,leaf,root,cmd.wan);}}cJSON_AddBoolToObject(o,"valid",ok);}
  else {v=cJSON_GetObjectItemCaseSensitive(j,"body");char *body=cJSON_PrintUnformatted(v);ok=S2_PAIR_Response(&p,(unsigned)cJSON_GetObjectItemCaseSensitive(j,"status")->valueint,body,strlen(body),now);free(body);cJSON_AddBoolToObject(o,"valid",ok);}
  S2_SESSION_REQUEST q;
  if(S2_PAIR_Request(&p,&q,now)){cJSON_AddStringToObject(o,"method",q.method);cJSON_AddStringToObject(o,"url",q.url);cJSON_AddStringToObject(o,"bearer",q.bearer);cJSON_AddStringToObject(o,"body",q.body);}
  cJSON_AddNumberToObject(o,"step",p.step);cJSON_AddNumberToObject(o,"error",p.error);cJSON_AddBoolToObject(o,"authenticated",p.authenticated);char *s=cJSON_PrintUnformatted(o);puts(s);fflush(stdout);free(s);cJSON_Delete(o);cJSON_Delete(j);
 }
 return 0;
}
