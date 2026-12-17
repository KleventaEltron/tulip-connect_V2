#define SYS_CONSOLE_PRINT(...) ((void)0)
#include "app_s2_pairing_tasks.h"
#include "files/s2/s2_pairing.h"
#include "files/s2/s2_pair_receipt.h"
#include "files/s2/s2_connection_same54.h"
#include "files/network_manager.h"
#include "library/tcpip/tcpip.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t simulatedMs,utc=1795600000;
static unsigned randomCalls,httpRequests,stops,cancels;
static bool endpointPresent;
static S2_CONNECTION_VALUES endpointValue;
static S2_TOKEN_STORE tokenStore;
uint8_t eui64[8]={0xfc,0xc2,0x3d,0xff,0xfe,0x58,0x47,0x93};bool eui64Filled=true;
uint64_t SYS_TIME_Counter64Get(void){return simulatedMs;}
uint32_t SYS_TIME_FrequencyGet(void){return 1000;}
uint32_t TCPIP_SNTP_UTCSecondsGet(void){return utc;}
bool TULIP_CryptoRandom(void *u,uint8_t *p,size_t n){(void)u;randomCalls++;memset(p,0x55,n);return true;}
bool NETWORK_MANAGER_IsReady(void){return true;}
bool NETWORK_MANAGER_RegisterDownCallback(void (*cb)(void)){(void)cb;return true;}
TCPIP_DNS_RESULT TCPIP_DNS_Resolve(const char *s,int type){(void)s;(void)type;return TCPIP_DNS_RES_OK;}
TCPIP_DNS_RESULT TCPIP_DNS_IsResolved(const char *s,IP_MULTI_ADDRESS *ip,int type){(void)s;(void)type;ip->v4Add.Val=0x01020304;return TCPIP_DNS_RES_OK;}
void APP_S2_SESSION_Stop(void){stops++;}
bool S2_CONNECTION_EnsureLoaded(void){return true;}
const S2_CONNECTION_VALUES *S2_CONNECTION_Current(void){return endpointPresent?&endpointValue:NULL;}
bool S2_CONNECTION_PrepareTokens(void){return endpointPresent;}
const S2_TOKEN_STORE *S2_CONNECTION_Tokens(void){return &tokenStore;}
S2_TOKEN_STORE_RESULT S2_TOKEN_STORE_Load(S2_TOKEN_STORE *s,S2_SESSION_TOKENS *out){(void)s;out->count=1;strcpy(out->token[0],"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=");return S2_TOKEN_STORE_OK;}
bool S2_CONNECTION_Unpaired(void){endpointPresent=false;return true;}
bool S2_CONNECTION_AdoptPair(const uint8_t id[16],const char *host,uint16_t port,const char *path,uint32_t ip,const char *client,const char *server,const char *token,bool wan,const uint8_t root[32],const uint8_t pairingRoot[32],const char *url){(void)id;(void)host;(void)port;(void)path;(void)ip;(void)client;(void)server;(void)token;(void)wan;(void)root;(void)pairingRoot;(void)url;assert(!"inspect tests must never adopt credentials");return false;}
bool S2_TLS_ClockReady(void){return true;}
bool S2_TLS_Initialize(S2_TLS *t,void *u,bool (*cb)(void *,const char *,size_t)){(void)u;(void)cb;memset(t,0,sizeof(*t));t->initialized=true;return true;}
void S2_TLS_Close(S2_TLS *t){t->state=S2_TLS_IDLE;}
void S2_TLS_Tasks(S2_TLS *t,uint32_t now){(void)t;(void)now;}
bool S2_TLS_StartPairing(S2_TLS *t,uint32_t ip,uint16_t port,const char *host,uint32_t now){(void)ip;(void)port;(void)now;strcpy(t->hostname,host);t->state=S2_TLS_VERIFIED;t->provisional=true;memset(t->rootFingerprint,0x22,32);memset(t->leafFingerprint,0x11,32);return true;}
bool S2_TLS_StartPinned(S2_TLS *t,uint32_t ip,uint16_t port,const char *host,const uint8_t pin[32],uint32_t now){(void)pin;bool ok=S2_TLS_StartPairing(t,ip,port,host,now);t->provisional=false;return ok;}
bool S2_TLS_StartPublic(S2_TLS *t,uint32_t ip,uint16_t port,const char *host,uint32_t now){return S2_TLS_StartPairing(t,ip,port,host,now);}
bool S2_TLS_Start(S2_TLS *t,uint32_t ip,uint16_t port,const char *host,const uint8_t *ca,size_t n,uint32_t now){(void)ca;(void)n;return S2_TLS_StartPairing(t,ip,port,host,now);}
bool S2_TLS_AuthenticateRoot(S2_TLS *t,const uint8_t root[32]){(void)root;t->provisional=false;return true;}
void S2_HTTPS_Stop(S2_HTTPS *h){if(h->tls)S2_TLS_Close(h->tls);memset(h,0,sizeof(*h));}
bool S2_HTTPS_Release(S2_HTTPS *h){h->tls=NULL;memset(h,0,sizeof(*h));return true;}
void S2_HTTPS_Tasks(S2_HTTPS *h,uint32_t now){(void)h;(void)now;}
bool S2_HTTPS_BeginRequest(S2_HTTPS *h,S2_TLS *t,uint16_t port,const S2_SESSION_REQUEST *q,uint32_t now){
 (void)port;(void)now;httpRequests++;memset(h,0,sizeof(*h));h->tls=t;h->state=S2_HTTPS_DONE;h->httpStatus=200;h->reusable=true;
 const char *reply="[\"v1\"]";
 if(strstr(q->url,"/endpoint"))reply="{\"name\":\"CEM\",\"deployment\":\"LAN\"}";
 if(strstr(q->url,"/nodes"))reply="[{\"id\":\"22222222-2222-4222-8222-222222222222\",\"role\":\"CEM\",\"brand\":\"Test\",\"modelName\":\"CEM\"}]";
 if(strstr(q->url,"/preparePairing")){h->httpStatus=204;reply="";}
 if(strstr(q->url,"/cancelPreparePairing")){h->httpStatus=204;reply="";cancels++;}
 strcpy(h->body,reply);h->bodyLength=strlen(reply);return true;
}
