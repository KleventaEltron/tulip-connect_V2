#ifndef S2_INSTALLATION_H
#define S2_INSTALLATION_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../eeprom.h"
#define S2_INSTALLATION_RECORD_SIZE SEEP_S2_INSTALLATION_RECORD_SIZE
#define S2_INSTALLATION_REPORT_SCHEMA 3u
#define S2_INSTALLATION_REPORT_WORDS 37u
/* Setting IDs are centralized in modbus/heatpump_parameters.h.
 * C030 litres, C031 thermal output in 100 W, C032 phases, C033 flags,
 * C034 commit=1: all five together. Optional C035 enables communication;
 * C035 alone toggles communication while retaining commissioning values. */
typedef struct {uint16_t litres,thermal100W;uint8_t phases,flags,enabled;} S2_INSTALLATION_VALUES;
typedef struct {
 void *user;
 bool (*read)(void *,unsigned,size_t,void *,size_t);
 bool (*write)(void *,unsigned,size_t,const void *,size_t);
 bool (*sync)(void *);
} S2_INSTALLATION_IO;
typedef enum {S2_INSTALLATION_EMPTY=0,S2_INSTALLATION_OK,S2_INSTALLATION_INVALID,S2_INSTALLATION_IO_ERROR} S2_INSTALLATION_RESULT;
typedef struct {S2_INSTALLATION_IO io;S2_INSTALLATION_VALUES values;uint32_t generation;int active;S2_INSTALLATION_RESULT result;} S2_INSTALLATION_STORE;
typedef struct {uint16_t value[6];uint8_t seen;bool invalid;} S2_INSTALLATION_BATCH;
bool S2_INSTALLATION_Reserved(uint16_t address);
bool S2_INSTALLATION_Stage(S2_INSTALLATION_BATCH *,uint16_t address,long value);
/* Five commissioning fields preserve enablement. C035 alone changes only
 * enablement; all six fields can be committed atomically. */
bool S2_INSTALLATION_ResolveBatch(const S2_INSTALLATION_BATCH *,const S2_INSTALLATION_VALUES *current,S2_INSTALLATION_VALUES *);
bool S2_INSTALLATION_BatchValues(const S2_INSTALLATION_BATCH *,S2_INSTALLATION_VALUES *);
bool S2_INSTALLATION_Valid(const S2_INSTALLATION_VALUES *);
bool S2_INSTALLATION_Load(S2_INSTALLATION_STORE *,const S2_INSTALLATION_IO *);
bool S2_INSTALLATION_Save(S2_INSTALLATION_STORE *,const S2_INSTALLATION_VALUES *);
#endif
