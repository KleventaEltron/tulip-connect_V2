#include <windows.h>
#include <bcrypt.h>
#include <stdlib.h>
static bool testHash(const void *p,size_t n,uint8_t out[32]) {
 BCRYPT_ALG_HANDLE alg=NULL;BCRYPT_HASH_HANDLE hash=NULL;DWORD length=0,returned=0;uint8_t *object=NULL;bool ok=false;
 if(n>0xffffffffu||BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)return false;
 if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&length,sizeof(length),&returned,0)<0)goto done;
 object=malloc(length);if(!object)goto done;
 if(BCryptCreateHash(alg,&hash,object,length,NULL,0,0)<0||BCryptHashData(hash,(PUCHAR)p,(ULONG)n,0)<0||BCryptFinishHash(hash,out,32,0)<0)goto done;ok=true;
 done:if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);free(object);return ok;
}
