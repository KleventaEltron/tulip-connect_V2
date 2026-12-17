int main(void) {
 int fd=1;char data[16]={0};WOLFSSL *saved=NULL;
 ready=0;
 assert(NET_PRES_EncGlue_StreamClientReceiveCb0(NULL,data,16,&fd)==WOLFSSL_CBIO_ERR_WANT_READ);
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,16,&fd)==WOLFSSL_CBIO_ERR_WANT_WRITE);
 connected=false;
 assert(NET_PRES_EncGlue_StreamClientReceiveCb0(NULL,data,16,&fd)==WOLFSSL_CBIO_ERR_CONN_CLOSE);
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,16,&fd)==WOLFSSL_CBIO_ERR_CONN_CLOSE);
 connected=true;ready=4;ioResult=2;
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,16,&fd)==2&&requested==4);
 assert(NET_PRES_EncGlue_StreamClientReceiveCb0(NULL,data,16,&fd)==2&&requested==4);
 ready=65535;ioResult=1;
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,1,&fd)==1&&requested==1);
 ioResult=0;
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,1,&fd)==WOLFSSL_CBIO_ERR_WANT_WRITE);
 assert(NET_PRES_EncGlue_StreamClientReceiveCb0(NULL,data,1,&fd)==WOLFSSL_CBIO_ERR_WANT_READ);
 ioResult=-1;
 assert(NET_PRES_EncGlue_StreamClientReceiveCb0(NULL,data,1,&fd)==WOLFSSL_CBIO_ERR_GENERAL);
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,1,&fd)==WOLFSSL_CBIO_ERR_GENERAL);
 assert(NET_PRES_EncGlue_StreamClientSendCb0(NULL,data,1,NULL)==WOLFSSL_CBIO_ERR_GENERAL);
 assert(NET_PRES_EncProviderStreamClientOpen0(1,&saved)&&saved==&instance);
 sniOk=false;assert(!NET_PRES_EncProviderStreamClientOpen0(1,&saved)&&freed==1);
 sniOk=true;fdOk=false;assert(!NET_PRES_EncProviderStreamClientOpen0(1,&saved)&&freed==2);
 newOk=false;assert(!NET_PRES_EncProviderStreamClientOpen0(1,&saved)&&freed==2);
 puts("Actual NET_PRES TLS callbacks: configured SNI, partial IO, zero/negative IO, closed TCP and setup cleanup passed.");return 0;
}
