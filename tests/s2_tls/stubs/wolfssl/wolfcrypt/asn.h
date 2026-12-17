#include "wolfssl/ssl.h"
typedef struct {int selfSigned,isCA;} DecodedCert;
#define CERT_TYPE 0
#define VERIFY 1
void wc_InitDecodedCert(DecodedCert *,const byte *,word32,void *);
int wc_ParseCert(DecodedCert *,int,int,void *);
void wc_FreeDecodedCert(DecodedCert *);
