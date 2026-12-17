#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#define HOST "configured.example.com"
#define WOLFSSL_CBIO_ERR_GENERAL -1
#define WOLFSSL_CBIO_ERR_WANT_READ -2
#define WOLFSSL_CBIO_ERR_WANT_WRITE -3
#define WOLFSSL_CBIO_ERR_CONN_CLOSE -4
#define SSL_SUCCESS 1
#define WOLFSSL_SUCCESS 1
#define WOLFSSL_SNI_HOST_NAME 0
static bool connected=true,newOk=true,fdOk=true,sniOk=true;
static unsigned freed,requested;static uint16_t ready;static int ioResult;
typedef struct {int dummy;} WOLFSSL;
static WOLFSSL instance;
static uint16_t readyIO(uintptr_t h) {(void)h;return ready;}
static bool isConnected(uintptr_t h) {(void)h;return connected;}
static int io(uintptr_t h,uint8_t *data,uint16_t size) {(void)h;(void)data;requested=size;return ioResult;}
typedef struct {uint16_t (*fpReadyToRead)(uintptr_t);uint16_t (*fpReadyToWrite)(uintptr_t);bool (*fpIsConnected)(uintptr_t);int (*fpRead)(uintptr_t,uint8_t*,uint16_t);int (*fpWrite)(uintptr_t,uint8_t*,uint16_t);} Transport;
static Transport transport={readyIO,readyIO,isConnected,io,io};
static struct {void *context;Transport *transObject;} net_pres_wolfSSLInfoStreamClient0={NULL,&transport};
static WOLFSSL *wolfSSL_new(void *ctx) {(void)ctx;return newOk?&instance:NULL;}
static int wolfSSL_set_fd(WOLFSSL *ssl,uintptr_t h) {(void)ssl;(void)h;return fdOk?1:0;}
static void wolfSSL_free(WOLFSSL *ssl) {assert(ssl==&instance);freed++;}
static int wolfSSL_UseSNI(WOLFSSL *ssl,int type,const char *host,unsigned size) {(void)ssl;(void)type;assert(size==strlen(HOST)&&memcmp(host,HOST,size)==0);return sniOk?1:0;}
