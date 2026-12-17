#include "s2_installation.h"
#include "../modbus/heatpump_parameters.h"
#include <string.h>
static uint16_t get16(const uint8_t *p) {return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
static void put16(uint8_t *p,uint16_t v) {p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint32_t get32(const uint8_t *p) {return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(uint8_t *p,uint32_t v) {unsigned i;for(i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t crc(const uint8_t *p,size_t n) {uint32_t v=~0u;size_t i;unsigned j;for(i=0;i<n;i++){v^=p[i];for(j=0;j<8;j++)v=(v>>1)^((0u-(v&1u))&0xedb88320u);}return ~v;}
bool S2_INSTALLATION_Reserved(uint16_t a) {return a>=S2_INSTALLATION_FIRST&&a<=S2_INSTALLATION_LAST;}
bool S2_INSTALLATION_Valid(const S2_INSTALLATION_VALUES *v) {
 return v&&v->litres!=65535u&&v->thermal100W!=65535u&&v->flags<=3u&&v->enabled<=1u&&
  (v->phases==0||v->phases==1||v->phases==3)&&
  (!(v->flags&1u)||v->litres>0)&&(!(v->flags&2u)||v->thermal100W>0);
}
bool S2_INSTALLATION_Stage(S2_INSTALLATION_BATCH *b,uint16_t a,long v) {
 unsigned index;
 if(!b||!S2_INSTALLATION_Reserved(a))return false;
 index=a-S2_INSTALLATION_FIRST;
 if(index>=6||v<0||v>65534||(b->seen&(1u<<index))) {b->invalid=true;return false;}
 b->value[index]=(uint16_t)v;b->seen|=(uint8_t)(1u<<index);return true;
}
bool S2_INSTALLATION_ResolveBatch(const S2_INSTALLATION_BATCH *b,const S2_INSTALLATION_VALUES *current,S2_INSTALLATION_VALUES *v) {
 if(!b||!v||b->invalid||(b->seen!=31u&&b->seen!=32u&&b->seen!=63u))return false;
 if(current)*v=*current;else memset(v,0,sizeof(*v));
 if(b->seen&31u) {
  if(b->value[4]!=1||b->value[2]>255||b->value[3]>255)return false;
  v->litres=b->value[0];v->thermal100W=b->value[1];v->phases=(uint8_t)b->value[2];v->flags=(uint8_t)b->value[3];
 }
 if(b->seen&32u) {if(b->value[5]>1)return false;v->enabled=(uint8_t)b->value[5];}
 return S2_INSTALLATION_Valid(v);
}
bool S2_INSTALLATION_BatchValues(const S2_INSTALLATION_BATCH *b,S2_INSTALLATION_VALUES *v) {
 return S2_INSTALLATION_ResolveBatch(b,NULL,v);
}
static bool decode(const uint8_t *b,S2_INSTALLATION_VALUES *v,uint32_t *g) {
 if(get32(b+SEEP_OFFSET_S2_INSTALLATION_COMMIT)!=0x5349434du||
    (get16(b+SEEP_OFFSET_S2_INSTALLATION_SCHEMA)!=0x5301&&get16(b+SEEP_OFFSET_S2_INSTALLATION_SCHEMA)!=0x5302)||
    get32(b+SEEP_OFFSET_S2_INSTALLATION_CRC32)!=crc(b,SEEP_OFFSET_S2_INSTALLATION_CRC32))return false;
 v->flags=b[SEEP_OFFSET_S2_INSTALLATION_FLAGS];
 v->phases=b[SEEP_OFFSET_S2_INSTALLATION_METER_PHASES];
 v->litres=get16(b+SEEP_OFFSET_S2_INSTALLATION_BUFFER_VOLUME_LITRES);
 v->thermal100W=get16(b+SEEP_OFFSET_S2_INSTALLATION_THERMAL_OUTPUT_100W);
 v->enabled=get16(b+SEEP_OFFSET_S2_INSTALLATION_SCHEMA)==0x5302?b[SEEP_OFFSET_S2_INSTALLATION_ENABLED]:0;
 if((get16(b+SEEP_OFFSET_S2_INSTALLATION_SCHEMA)==0x5301&&b[SEEP_OFFSET_S2_INSTALLATION_ENABLED]!=0)||
    b[SEEP_OFFSET_S2_INSTALLATION_RESERVED]||b[SEEP_OFFSET_S2_INSTALLATION_RESERVED+1]||
    b[SEEP_OFFSET_S2_INSTALLATION_RESERVED+2]||!S2_INSTALLATION_Valid(v))return false;
 *g=get32(b+SEEP_OFFSET_S2_INSTALLATION_GENERATION);return true;
}
bool S2_INSTALLATION_Load(S2_INSTALLATION_STORE *s,const S2_INSTALLATION_IO *io) {
 uint8_t raw[2][S2_INSTALLATION_RECORD_SIZE];S2_INSTALLATION_VALUES v[2];uint32_t g[2];bool valid[2];unsigned i;int chosen;
 if(!s||!io||!io->read||!io->write||!io->sync)return false;
 memset(s,0,sizeof(*s));s->io=*io;s->active=-1;
 for(i=0;i<2;i++) {if(!io->read(io->user,i,0,raw[i],S2_INSTALLATION_RECORD_SIZE)){s->result=S2_INSTALLATION_IO_ERROR;return false;}valid[i]=decode(raw[i],&v[i],&g[i]);}
 if(!valid[0]&&!valid[1]) {
  bool erased=true;size_t j;
  for(i=0;i<2;i++)for(j=0;j<S2_INSTALLATION_RECORD_SIZE;j++)if(raw[i][j]!=255u)erased=false;
  s->result=erased?S2_INSTALLATION_EMPTY:S2_INSTALLATION_INVALID;return true;
 }
 chosen=valid[1]&&(!valid[0]||((uint32_t)(g[1]-g[0])!=0&&(uint32_t)(g[1]-g[0])<0x80000000u))?1:0;
 s->values=v[chosen];s->generation=g[chosen];s->active=chosen;s->result=S2_INSTALLATION_OK;return true;
}
bool S2_INSTALLATION_Save(S2_INSTALLATION_STORE *s,const S2_INSTALLATION_VALUES *v) {
 uint8_t raw[S2_INSTALLATION_RECORD_SIZE]={0},check[S2_INSTALLATION_RECORD_SIZE],zero[sizeof(uint32_t)]={0};unsigned slot;
 if(!s||!S2_INSTALLATION_Valid(v)||!s->io.read||!s->io.write||!s->io.sync)return false;
 if(s->active>=0&&s->values.litres==v->litres&&s->values.thermal100W==v->thermal100W&&s->values.phases==v->phases&&s->values.flags==v->flags&&s->values.enabled==v->enabled)return true;
 slot=s->active==0?1u:0u;
 put16(raw+SEEP_OFFSET_S2_INSTALLATION_SCHEMA,0x5302);
 raw[SEEP_OFFSET_S2_INSTALLATION_ENABLED]=v->enabled;
 raw[SEEP_OFFSET_S2_INSTALLATION_FLAGS]=v->flags;
 raw[SEEP_OFFSET_S2_INSTALLATION_METER_PHASES]=v->phases;
 put16(raw+SEEP_OFFSET_S2_INSTALLATION_BUFFER_VOLUME_LITRES,v->litres);
 put16(raw+SEEP_OFFSET_S2_INSTALLATION_THERMAL_OUTPUT_100W,v->thermal100W);
 put32(raw+SEEP_OFFSET_S2_INSTALLATION_GENERATION,s->generation+1u);
 put32(raw+SEEP_OFFSET_S2_INSTALLATION_CRC32,crc(raw,SEEP_OFFSET_S2_INSTALLATION_CRC32));
 put32(raw+SEEP_OFFSET_S2_INSTALLATION_COMMIT,0x5349434du);
 if(!s->io.write(s->io.user,slot,SEEP_OFFSET_S2_INSTALLATION_COMMIT,zero,sizeof(zero))||!s->io.sync(s->io.user)||
    !s->io.write(s->io.user,slot,SEEP_OFFSET_S2_INSTALLATION_SCHEMA,raw,SEEP_OFFSET_S2_INSTALLATION_COMMIT)||!s->io.sync(s->io.user)||
    !s->io.read(s->io.user,slot,SEEP_OFFSET_S2_INSTALLATION_SCHEMA,check,SEEP_OFFSET_S2_INSTALLATION_COMMIT)||memcmp(check,raw,SEEP_OFFSET_S2_INSTALLATION_COMMIT)||
    !s->io.write(s->io.user,slot,SEEP_OFFSET_S2_INSTALLATION_COMMIT,raw+SEEP_OFFSET_S2_INSTALLATION_COMMIT,sizeof(uint32_t))||!s->io.sync(s->io.user)||
    !s->io.read(s->io.user,slot,SEEP_OFFSET_S2_INSTALLATION_SCHEMA,check,S2_INSTALLATION_RECORD_SIZE)||memcmp(check,raw,S2_INSTALLATION_RECORD_SIZE)) {s->result=S2_INSTALLATION_IO_ERROR;return false;}
 s->values=*v;s->generation++;s->active=(int)slot;s->result=S2_INSTALLATION_OK;return true;
}
