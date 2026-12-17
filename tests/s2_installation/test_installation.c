#include "s2_installation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[2][24];static int budget=-1,writes;
static bool readData(void *u,unsigned slot,size_t offset,void *p,size_t n) {(void)u;assert(slot<2&&offset+n<=24);memcpy(p,memory[slot]+offset,n);return true;}
static bool writeData(void *u,unsigned slot,size_t offset,const void *p,size_t n) {
 size_t i;(void)u;assert(slot<2&&offset+n<=24);
 for(i=0;i<n;i++) {if(budget==0)return false;if(budget>0)budget--;memory[slot][offset+i]=((const uint8_t*)p)[i];writes++;}return true;
}
static bool syncData(void *u) {(void)u;return budget!=0;}
int main(void) {
 S2_INSTALLATION_IO io={0,readData,writeData,syncData};S2_INSTALLATION_STORE s,reboot;
 S2_INSTALLATION_VALUES a={200,80,1,3,0},b={300,120,3,3,0},v;
 S2_INSTALLATION_BATCH batch={0};uint8_t backup[2][24];int i;
 assert(S2_INSTALLATION_Reserved(0xc030)&&S2_INSTALLATION_Reserved(0xc03f)&&!S2_INSTALLATION_Reserved(0x305));
 assert(S2_INSTALLATION_Stage(&batch,0xc030,200));assert(!S2_INSTALLATION_BatchValues(&batch,&v));
 assert(S2_INSTALLATION_Stage(&batch,0xc031,80));assert(S2_INSTALLATION_Stage(&batch,0xc032,1));
 assert(S2_INSTALLATION_Stage(&batch,0xc033,3));assert(S2_INSTALLATION_Stage(&batch,0xc034,1));
 assert(S2_INSTALLATION_BatchValues(&batch,&v)&&v.litres==200&&v.thermal100W==80);
 assert(!S2_INSTALLATION_Stage(&batch,0xc030,200));assert(!S2_INSTALLATION_BatchValues(&batch,&v));
 memset(&batch,0,sizeof(batch));assert(!S2_INSTALLATION_Stage(&batch,0xc03f,1));
 memset(&batch,0,sizeof(batch));assert(!S2_INSTALLATION_Stage(&batch,0xc030,-1));
 v=a;v.phases=2;assert(!S2_INSTALLATION_Valid(&v));v=a;v.litres=0;assert(!S2_INSTALLATION_Valid(&v));
 v=a;v.thermal100W=0;assert(!S2_INSTALLATION_Valid(&v));v.flags=1;assert(S2_INSTALLATION_Valid(&v));
 memset(memory,255,sizeof(memory));assert(S2_INSTALLATION_Load(&s,&io)&&s.result==S2_INSTALLATION_EMPTY&&writes==0);
 assert(S2_INSTALLATION_Save(&s,&a));
 /* Golden schema 2 bytes; schema 1 compatibility is checked separately. */
 {const uint8_t schema2Format[24]={0x02,0x53,0x03,0x01,0xc8,0x00,0x50,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0xe0,0x53,0x08,0x02,0x4d,0x43,0x49,0x53};
  assert(!memcmp(memory[0],schema2Format,sizeof(schema2Format)));}
 assert(S2_INSTALLATION_Load(&reboot,&io)&&reboot.values.litres==200);
 i=writes;assert(S2_INSTALLATION_Save(&reboot,&a)&&writes==i);
 memcpy(backup,memory,sizeof(memory));
 /* Every interrupted byte budget retains a complete old or new record. */
 for(i=0;i<=28;i++) {
  memcpy(memory,backup,sizeof(memory));budget=-1;assert(S2_INSTALLATION_Load(&s,&io));budget=i;
  (void)S2_INSTALLATION_Save(&s,&b);budget=-1;assert(S2_INSTALLATION_Load(&reboot,&io));
  assert(reboot.active>=0);assert((reboot.values.litres==200&&reboot.values.thermal100W==80)||(reboot.values.litres==300&&reboot.values.thermal100W==120));
 }
 memcpy(memory,backup,sizeof(memory));assert(S2_INSTALLATION_Load(&s,&io));assert(S2_INSTALLATION_Save(&s,&b));
 memory[s.active][5]^=1;assert(S2_INSTALLATION_Load(&reboot,&io)&&reboot.values.litres==200);
 /* Old schema 1 records load disabled without rewriting commissioning. */
 {const uint8_t legacy[24]={1,0x53,3,1,200,0,80,0,0,0,0,0,1,0,0,0,0x12,0xe7,0xc0,0x2b,0x4d,0x43,0x49,0x53};
  memset(memory,255,sizeof(memory));memcpy(memory[0],legacy,24);budget=-1;
  assert(S2_INSTALLATION_Load(&s,&io)&&s.values.enabled==0&&s.values.litres==200);
  i=writes;assert(S2_INSTALLATION_Save(&s,&s.values)&&writes==i);
 }
 /* Standalone toggles preserve configuration; legacy groups preserve enable. */
 memset(&batch,0,sizeof(batch));assert(S2_INSTALLATION_Stage(&batch,0xc035,1));
 assert(S2_INSTALLATION_ResolveBatch(&batch,&s.values,&v)&&v.enabled==1&&v.litres==200&&v.thermal100W==80);
 assert(S2_INSTALLATION_Save(&s,&v));assert(S2_INSTALLATION_Load(&reboot,&io)&&reboot.values.enabled==1);
 i=writes;assert(S2_INSTALLATION_Save(&reboot,&v)&&writes==i);
 memset(&batch,0,sizeof(batch));assert(S2_INSTALLATION_Stage(&batch,0xc035,0));
 assert(S2_INSTALLATION_ResolveBatch(&batch,&reboot.values,&v)&&!v.enabled&&v.litres==200&&v.flags==3);
 assert(S2_INSTALLATION_Save(&reboot,&v));assert(S2_INSTALLATION_Load(&s,&io)&&!s.values.enabled);
 memset(&batch,0,sizeof(batch));assert(S2_INSTALLATION_Stage(&batch,0xc035,2));assert(!S2_INSTALLATION_BatchValues(&batch,&v));
 memset(&batch,0,sizeof(batch));assert(S2_INSTALLATION_Stage(&batch,0xc030,200));assert(S2_INSTALLATION_Stage(&batch,0xc035,1));
 assert(!S2_INSTALLATION_BatchValues(&batch,&v));
 memset(&batch,0,sizeof(batch));
 for(unsigned j=0;j<5;j++)assert(S2_INSTALLATION_Stage(&batch,(uint16_t)(0xc030+j),(long[]){200,80,1,3,1}[j]));
 a.enabled=1;assert(S2_INSTALLATION_ResolveBatch(&batch,&a,&v)&&v.enabled==1);
 assert(S2_INSTALLATION_Stage(&batch,0xc035,0));assert(S2_INSTALLATION_ResolveBatch(&batch,&a,&v)&&!v.enabled);
 /* Power cuts while disabling retain a complete, CRC-checked old or new state. */
 a.enabled=1;assert(S2_INSTALLATION_Save(&s,&a));memcpy(backup,memory,sizeof(memory));
 for(i=0;i<=28;i++) {
  memcpy(memory,backup,sizeof(memory));budget=-1;assert(S2_INSTALLATION_Load(&s,&io));v=s.values;v.enabled=0;
  budget=i;(void)S2_INSTALLATION_Save(&s,&v);budget=-1;assert(S2_INSTALLATION_Load(&reboot,&io));
  assert(reboot.active>=0&&reboot.values.litres==200&&reboot.values.enabled<=1);
 }
 puts("Installation journal: exact batch, validation, no-op wear avoidance, reboot, corruption and interrupted writes passed.");return 0;
}
