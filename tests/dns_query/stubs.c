#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#define TCPIP_STACK_USE_IPV4
#define TCPIP_DNS_DEBUG_LEVEL 0
#define TCPIP_DNS_DEBUG_MASK_SKT_UPDATE 1
#define TCPIP_DNS_FLAG_ENTRY_COMPLETE 1
#define TCPIP_DNS_SERVER_PORT 53
#define IP_ADDRESS_TYPE_IPV4 1
#define TCPIP_DNS_RES_OK 0
#define TCPIP_DNS_RES_PENDING 1
#define TCPIP_DNS_RES_NO_INTERFACE -7
#define TCPIP_DNS_RES_SOCKET_ERROR -10
#define TCPIP_DNS_RES_INTERNAL_ERROR -11
#define TCPIP_DNS_EVENT_NO_INTERFACE 1
#define TCPIP_DNS_EVENT_SOCKET_ERROR 2
#define TCPIP_DNS_EVENT_INTERNAL_ERROR 3
#define TCPIP_DNS_EVENT_NAME_QUERY 4
#define _DNSAssertCond(c,f,l) assert(c)
#define _DNS_DbgArpFlush(a,b,c,d,e) ((void)0)
#define _DNSNotifyClients(a,b,c) ((void)0)
typedef int TCPIP_DNS_RESULT;
typedef int TCPIP_DNS_EVENT_TYPE;
typedef int UDP_SOCKET;
typedef union {uint32_t Val;uint8_t v[4];} IPV4_ADDR;
typedef union {IPV4_ADDR v4Add;} IP_MULTI_ADDRESS;
typedef struct {IPV4_ADDR dnsServer[2],netIPAddr;} TCPIP_NET_IF;
typedef union {uint16_t Val;uint8_t v[2];} WORD;
typedef struct {WORD TransactionID,Flags,Questions,Answers,AuthoritativeRecords,AdditionalRecords;} TCPIP_DNS_HEADER;
typedef struct {struct {struct {uint16_t value;} flags;} hEntry;TCPIP_NET_IF *currNet;size_t currServerIx;WORD transactionId;uint8_t resolve_type;const char *pHostName;} TCPIP_DNS_HASH_ENTRY;
typedef struct {int ipAddressType;UDP_SOCKET dnsSocket;} TCPIP_DNS_DCPT;
static bool selectOk=true,bindOk=true,destinationOk=true,txOk=true;
static unsigned binds,flushes;
static uint32_t socketSource,socketDestination,sentDestination,sentSource;
static uint8_t tx[512];static uint16_t offset;
static bool _DNS_SelectIntf(TCPIP_DNS_DCPT *d,TCPIP_DNS_HASH_ENTRY *e) {(void)d;(void)e;return selectOk;}
static bool TCPIP_ARP_EntryRemove(const TCPIP_NET_IF *n,const IPV4_ADDR *a) {(void)n;(void)a;return true;}
static unsigned TCPIP_UDP_PutIsReady(UDP_SOCKET s) {(void)s;return txOk?sizeof(tx):0;}
static bool TCPIP_UDP_TxOffsetSet(UDP_SOCKET s,uint16_t n,bool relative) {(void)s;assert(!relative);offset=n;return true;}
static uint8_t *TCPIP_UDP_TxPointerGet(UDP_SOCKET s) {(void)s;return tx;}
static bool TCPIP_UDP_Bind(UDP_SOCKET s,int type,unsigned port,IP_MULTI_ADDRESS *a) {(void)s;(void)type;(void)port;binds++;if(!bindOk)return false;socketSource=a->v4Add.Val;return true;}
static bool TCPIP_UDP_DestinationIPAddressSet(UDP_SOCKET s,int type,IP_MULTI_ADDRESS *a) {(void)s;(void)type;if(!destinationOk)return false;socketDestination=a->v4Add.Val;return true;}
static bool TCPIP_UDP_DestinationPortSet(UDP_SOCKET s,unsigned port) {(void)s;assert(port==53);return true;}
static unsigned TCPIP_UDP_Flush(UDP_SOCKET s) {(void)s;flushes++;sentDestination=socketDestination;sentSource=socketSource;return offset;}
static unsigned SYS_RANDOM_PseudoGet(void) {return 123;}
static uint16_t TCPIP_Helper_htons(uint16_t n) {return (uint16_t)((n<<8)|(n>>8));}
static void _DNSPutString(uint8_t **p,const char *name) {size_t n=strlen(name);assert(n<63);*(*p)++=(uint8_t)n;memcpy(*p,name,n);*p+=n;*(*p)++=0;}
