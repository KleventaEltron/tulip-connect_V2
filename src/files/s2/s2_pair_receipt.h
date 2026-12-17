#ifndef S2_PAIR_RECEIPT_H
#define S2_PAIR_RECEIPT_H
#include "s2_installation_same54.h"
typedef struct {
    uint8_t request[16], action, state, error, hold;
    uint32_t serial, expires, generation;
    int slot;
} S2_PAIR_RECEIPT;
bool S2_PAIR_RECEIPT_Load(S2_PAIR_RECEIPT *);
bool S2_PAIR_RECEIPT_Save(S2_PAIR_RECEIPT *);
#endif
